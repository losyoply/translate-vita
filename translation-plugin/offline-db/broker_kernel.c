/* GPL-3.0. A single-purpose, read-only broker for the selected local
 * translation index. No caller-selected path, write, or kernel handle API.
 * Filesystem work runs on our own worker, not a game's syscall thread. */
#include "broker_core.h"
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/sysroot.h>
#include <psp2kern/kernel/iofilemgr.h>
#include <psp2kern/kernel/modulemgr.h>
#include <string.h>

enum { FREE, PREP, QUEUED, RUNNING, DONE, ABANDONED, STOPPING };
static unsigned phase,stop;
static SceUID event=-1,thread=-1;
static int caller;
static VtbState session;
static VtbRequest request;
static VtbReply reply;
static unsigned get(unsigned *p){return __atomic_load_n(p,__ATOMIC_ACQUIRE);}
static void put(unsigned *p,unsigned v){__atomic_store_n(p,v,__ATOMIC_RELEASE);}
static int change(unsigned from,unsigned to){return __atomic_compare_exchange_n(&phase,&from,to,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);}
static int authorized(int pid){char title[32]={0};return pid>0&&ksceKernelGetProcessTitleId(pid,title,sizeof(title))>=0&&!memcmp(title,VTB_TITLE,sizeof(VTB_TITLE));}
static int open_ro(const char *p){return ksceIoOpen(p,SCE_O_RDONLY,0);}
static int read_at(int fd,void *p,unsigned n,uint32_t off){return ksceIoPread(fd,p,n,(SceOff)off);}
static int file_size(int fd,uint32_t *n){SceIoStat st;int rc=ksceIoGetstatByFd(fd,&st);if(rc<0)return rc;if(!SCE_S_ISREG(st.st_mode)||st.st_size<0||(uint64_t)st.st_size>VTB_MAX_DB)return VTB_FORMAT;*n=(uint32_t)st.st_size;return 0;}
static int close_ro(int fd){return ksceIoClose(fd);}
static const VtbIo io={open_ro,read_at,file_size,close_ro};

static int worker(SceSize args,void *arg){(void)args;(void)arg;
    while(!get(&stop)){
        SceUInt timeout=1000000;ksceKernelWaitEventFlag(event,1,SCE_EVENT_WAITOR|SCE_EVENT_WAITCLEAR_PAT,0,&timeout);
        if(get(&stop))break;
        if(session.owner&&!authorized(session.owner))vtb_close(&session,&io);
        if(!change(QUEUED,RUNNING))continue;
        if(!authorized(caller)){memset(&reply,0,sizeof(reply));reply.abi=VTB_ABI;reply.status=VTB_DENIED;}
        else vtb_run(&session,&io,caller,&request,&reply);
        if(!change(RUNNING,DONE)){
            /* Timeout: caller no longer owns reply. Drop even a successful
             * open, so abandoned work cannot leave a retained handle. */
            vtb_close(&session,&io);memset(&reply,0,sizeof(reply));put(&phase,FREE);
        }
    }
    vtb_close(&session,&io);return 0;
}

int vtoBrokerCall(const VtbRequest *q,VtbReply *out){
    int state,rc=VTB_DENIED,pid=ksceKernelGetProcessId();ENTER_SYSCALL(state);
    if(!authorized(pid))goto end;
    rc=VTB_BUSY;if(!change(FREE,PREP))goto end;
    if(!q||!out||ksceKernelMemcpyUserToKernel(&request,q,sizeof(request))<0){rc=VTB_INVALID;put(&phase,FREE);goto end;}
    caller=pid;put(&phase,QUEUED);
    if(ksceKernelSetEventFlag(event,1)<0){if(change(QUEUED,FREE)){rc=VTB_IO;goto end;}}
    uint64_t start=ksceKernelGetSystemTimeWide();
    for(;;){
        unsigned p=get(&phase);
        if(p==DONE){rc=ksceKernelMemcpyKernelToUser(out,&reply,sizeof(reply))<0?VTB_INVALID:0;put(&phase,FREE);break;}
        if(ksceKernelGetSystemTimeWide()-start>=2000000u){
            if(change(QUEUED,FREE)||change(RUNNING,ABANDONED)){rc=VTB_TIMEOUT;break;}
            /* Worker raced to DONE, collect it rather than orphaning it. */
            continue;
        }
        ksceKernelDelayThread(1000);
    }
end: EXIT_SYSCALL(state);return rc;
}

int module_start(SceSize args,void *arg){(void)args;(void)arg;vtb_init(&session);put(&stop,0);put(&phase,FREE);
    event=ksceKernelCreateEventFlag("vtOfflineFile",0,0,0);if(event<0)return SCE_KERNEL_START_FAILED;
    thread=ksceKernelCreateThread("vtOfflineRead",worker,0x60,16*1024,0,0,0);
    if(thread<0||ksceKernelStartThread(thread,0,0)<0){if(thread>=0)ksceKernelDeleteThread(thread);ksceKernelDeleteEventFlag(event);thread=event=-1;return SCE_KERNEL_START_FAILED;}
    return SCE_KERNEL_START_SUCCESS;
}
int module_stop(SceSize args,void *arg){(void)args;(void)arg;
    if(!change(FREE,STOPPING))return SCE_KERNEL_STOP_FAIL;
    put(&stop,1);ksceKernelSetEventFlag(event,1);
    SceUInt timeout=3000000;if(ksceKernelWaitThreadEnd(thread,0,&timeout)<0)return SCE_KERNEL_STOP_FAIL;
    ksceKernelDeleteThread(thread);ksceKernelDeleteEventFlag(event);thread=event=-1;return SCE_KERNEL_STOP_SUCCESS;
}
