/* GPL-3.0. A single-purpose, read-only broker for the selected local
 * translation index. No caller-selected path, write, or kernel handle API.
 * Filesystem work runs on our own worker, not a game's syscall thread. */
#include "broker_core.h"
#include "prefs_record.h"
#include "prefs_write.h"
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/iofilemgr.h>
#include <psp2kern/kernel/modulemgr.h>
#include <string.h>

enum { FREE, PREP, QUEUED, RUNNING, DONE, COPYING, REAPING, ABANDONED, STOPPING };
static unsigned phase,stop;
static SceUID event=-1,done_event=-1,thread=-1;
static int caller,caller_thread,owner_thread;
static VtbState session;
static VtbPrefsRequest request;
static VtbReply reply;
static unsigned get(unsigned *p){return __atomic_load_n(p,__ATOMIC_ACQUIRE);}
static void put(unsigned *p,unsigned v){__atomic_store_n(p,v,__ATOMIC_RELEASE);}
static int change(unsigned from,unsigned to){return __atomic_compare_exchange_n(&phase,&from,to,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);}
static int caller_title(int pid,char title[32]){
    memset(title,0,32);
    if(pid<=0||ksceKernelGetProcessTitleId(pid,title,32)<0)return 0;
#ifdef VTB_GENERIC
    return vtb_title_allowed(title);
#else
    return !memcmp(title,VTB_TITLE,sizeof(VTB_TITLE));
#endif
}
static int authorized(int pid){char title[32];return caller_title(pid,title);}
static int thread_alive(int pid,int tid){SceKernelThreadInfo info={0};info.size=sizeof(info);return tid>0&&ksceKernelGetThreadInfo(tid,&info)>=0&&info.processId==pid&&!(info.status&(SCE_THREAD_DORMANT|SCE_THREAD_DEAD));}
static int open_ro(const char *p){return ksceIoOpen(p,SCE_O_RDONLY,0);}
static int read_at(int fd,void *p,unsigned n,uint32_t off){return ksceIoPread(fd,p,n,(SceOff)off);}
static int file_size(int fd,uint32_t *n){SceIoStat st;int rc=ksceIoGetstatByFd(fd,&st);if(rc<0)return rc;if(!SCE_S_ISREG(st.st_mode)||st.st_size<0||(uint64_t)st.st_size>VTB_MAX_DB)return VTB_FORMAT;*n=(uint32_t)st.st_size;return 0;}
static int close_ro(int fd){return ksceIoClose(fd);}
static const VtbIo io={open_ro,read_at,file_size,close_ro};
/* Only vtb_run_prefs can call this, with a kernel-derived title and one
 * of two fixed files. No user-supplied path, length or raw file content. */
static int write_prefs(const char *path,const unsigned char *data,unsigned n){
    if(n!=VTP_BYTES||!vtp_parse(data,n).valid)return VTB_INVALID;
    char dir[sizeof(VTB_ROOT)];memcpy(dir,path,sizeof(dir)-1);dir[sizeof(dir)-1]=0;
    const char *index="ux0:data/VitaTranslateOffline/index";SceIoStat st;int rc=ksceIoGetstat(index,&st);
    if(rc==(int)0x80010002){rc=ksceIoMkdir(index,0777);if(rc<0)return rc;}else if(rc<0||!SCE_S_ISDIR(st.st_mode))return VTB_IO;
    rc=ksceIoGetstat(dir,&st);if(rc==(int)0x80010002){rc=ksceIoMkdir(dir,0777);if(rc<0)return rc;}else if(rc<0||!SCE_S_ISDIR(st.st_mode))return VTB_IO;
    int fd=ksceIoOpen(path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);if(fd<0)return fd;
    return vtb_finish_prefs_write(fd,data,n,ksceIoWrite,ksceIoSyncByFd,ksceIoClose);
}
static void close_session(void){vtb_close(&session,&io);owner_thread=0;}

static int worker(SceSize args,void *arg){(void)args;(void)arg;
    while(!get(&stop)){
        SceUInt timeout=1000000;ksceKernelWaitEventFlag(event,1,SCE_EVENT_WAITOR|SCE_EVENT_WAITCLEAR_PAT,0,&timeout);
        if(get(&stop))break;
        if(session.owner&&(!authorized(session.owner)||!thread_alive(session.owner,owner_thread)))close_session();
        /* A game can disappear after the worker completed but before its
         * syscall copied the reply. Claim DONE before inspecting caller
         * identity; never overwrite a reply in COPYING. */
        if(change(DONE,REAPING)){
            if(!thread_alive(caller,caller_thread)){close_session();memset(&reply,0,sizeof(reply));put(&phase,FREE);}
            else {put(&phase,DONE);ksceKernelSetEventFlag(done_event,1);}
        }
        if(!change(QUEUED,RUNNING))continue;
        char title[32];
        int prefs=request.header.op==VTB_PREFS_GET||request.header.op==VTB_PREFS_SET;
        if(!caller_title(caller,title)||!thread_alive(caller,caller_thread)||(session.owner&&(session.owner!=caller||(!prefs&&owner_thread!=caller_thread)))){memset(&reply,0,sizeof(reply));reply.abi=VTB_ABI;reply.status=VTB_DENIED;}
        else if(prefs)vtb_run_prefs(&io,write_prefs,title,&request,&reply);
        else {vtb_run_title(&session,&io,caller,title,&request.header,&reply);owner_thread=session.owner?caller_thread:0;}
        if(!change(RUNNING,DONE)){
            /* Timeout: caller no longer owns reply. Drop even a successful
             * open, so abandoned work cannot leave a retained handle. */
            if(!prefs)close_session();
            memset(&reply,0,sizeof(reply));put(&phase,FREE);
        }else ksceKernelSetEventFlag(done_event,1);
    }
    close_session();return 0;
}

int vtoBrokerCall(const VtbRequest *q,VtbReply *out){
    int state,rc=VTB_DENIED,pid=ksceKernelGetProcessId();ENTER_SYSCALL(state);
#ifdef VTB_RELEASE_DIGEST
    /* The manager may ask only for a constant public release identifier.
     * It cannot open an index, access preferences or submit a path. */
    char manager_title[32]={0};
    if(pid>0&&ksceKernelGetProcessTitleId(pid,manager_title,sizeof(manager_title))>=0&&
       !memcmp(manager_title,"VTTR00001",sizeof("VTTR00001"))){
        static const char digest[]=VTB_RELEASE_DIGEST;
        VtbRequest status_req;
        if(sizeof(digest)!=VTB_RELEASE_DIGEST_BYTES+1||!q||!out||
           ksceKernelMemcpyUserToKernel(&status_req,q,sizeof(status_req))<0||
           status_req.abi!=VTB_ABI||status_req.op!=VTB_RELEASE_STATUS||
           status_req.ticket||status_req.offset||status_req.length)goto end;
        rc=VTB_BUSY;if(!change(FREE,PREP))goto end;
        memset(&reply,0,sizeof(reply));reply.abi=VTB_ABI;
        reply.length=VTB_RELEASE_DIGEST_BYTES;memcpy(reply.data,digest,reply.length);
        rc=ksceKernelMemcpyKernelToUser(out,&reply,sizeof(reply))<0?VTB_INVALID:0;
        put(&phase,FREE);goto end;
    }
#endif
    if(!authorized(pid))goto end;
    rc=VTB_BUSY;if(!change(FREE,PREP))goto end;
    memset(&request,0,sizeof(request));
    if(!q||!out||ksceKernelMemcpyUserToKernel(&request.header,q,sizeof(request.header))<0){rc=VTB_INVALID;put(&phase,FREE);goto end;}
    if(request.header.op==VTB_PREFS_SET&&ksceKernelMemcpyUserToKernel(request.fields,(const unsigned char*)q+sizeof(request.header),sizeof(request.fields))<0){rc=VTB_INVALID;put(&phase,FREE);goto end;}
    caller=pid;caller_thread=ksceKernelGetThreadId();
    /* Clear only our completion flag before publishing the next request. */
    ksceKernelClearEventFlag(done_event,0);put(&phase,QUEUED);
    if(ksceKernelSetEventFlag(event,1)<0){if(change(QUEUED,FREE)){rc=VTB_IO;goto end;}}
    uint64_t start=ksceKernelGetSystemTimeWide();
    for(;;){
        unsigned p=get(&phase);
        if(p==DONE&&change(DONE,COPYING)){rc=ksceKernelMemcpyKernelToUser(out,&reply,sizeof(reply))<0?VTB_INVALID:0;put(&phase,FREE);break;}
        if(p==FREE||p==STOPPING){rc=VTB_STALE;break;}
        uint64_t elapsed=ksceKernelGetSystemTimeWide()-start;
        if(elapsed>=2000000u){
            if(change(QUEUED,FREE)||change(RUNNING,ABANDONED)){rc=VTB_TIMEOUT;break;}
            /* Worker raced to DONE, collect it rather than orphaning it. */
            ksceKernelDelayThread(1000);continue;
        }
        /* Wake immediately on completion. A bounded watchdog also handles
         * missed/spurious notifications without changing the 2s deadline.
         * The atomic phase, not the event bit, authorizes copying. */
        SceUInt wait=(SceUInt)(2000000u-elapsed);if(wait>10000u)wait=10000u;
        ksceKernelWaitEventFlag(done_event,1,SCE_EVENT_WAITOR|SCE_EVENT_WAITCLEAR_PAT,0,&wait);
    }
end: EXIT_SYSCALL(state);return rc;
}

int module_start(SceSize args,void *arg){(void)args;(void)arg;vtb_init(&session);put(&stop,0);put(&phase,FREE);
    event=ksceKernelCreateEventFlag("vtOfflineFile",0,0,0);if(event<0)return SCE_KERNEL_START_FAILED;
    done_event=ksceKernelCreateEventFlag("vtOfflineDone",0,0,0);if(done_event<0){ksceKernelDeleteEventFlag(event);event=-1;return SCE_KERNEL_START_FAILED;}
    thread=ksceKernelCreateThread("vtOfflineRead",worker,0x60,16*1024,0,0,0);
    if(thread<0||ksceKernelStartThread(thread,0,0)<0){if(thread>=0)ksceKernelDeleteThread(thread);ksceKernelDeleteEventFlag(done_event);ksceKernelDeleteEventFlag(event);thread=event=done_event=-1;return SCE_KERNEL_START_FAILED;}
    return SCE_KERNEL_START_SUCCESS;
}
int module_stop(SceSize args,void *arg){(void)args;(void)arg;
    if(get(&phase)!=STOPPING&&!change(FREE,STOPPING))return SCE_KERNEL_STOP_FAIL;
    put(&stop,1);ksceKernelSetEventFlag(event,1);
    SceUInt timeout=3000000;if(ksceKernelWaitThreadEnd(thread,0,&timeout)<0)return SCE_KERNEL_STOP_FAIL;
    ksceKernelDeleteThread(thread);ksceKernelDeleteEventFlag(done_event);ksceKernelDeleteEventFlag(event);thread=event=done_event=-1;return SCE_KERNEL_STOP_SUCCESS;
}
