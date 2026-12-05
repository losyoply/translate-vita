/* GPL-3.0. Integrated, isolated offline hook trial. No network, OCR, file
 * output or game heap. Uses the existing desktop plugin's framebuffer guard
 * and the pinned Rubi register-preserving observer. Never ship both display
 * hooks in the same game. Unpinned builds are display-only (no text patch). */
#include <psp2/appmgr.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <taihen.h>
#include "capture_core.h"
#include "trial_status.h"
#include "trial_version.h"
#ifdef VTC_TRIAL_LOCAL_PIN_101
#include "trial_pin_101.h"
#endif
#include "sfo.h"
#include "vjo_import.h"
#include "../native-capture/render_guard.h"
#include "../native-capture/capture_protocol.h"
#include "trial_paint.h"
#ifdef VTC_TRIAL_LOOKUP
#include "../offline-db/game_lookup.h"
#include "../offline-manager/offline_ui.h"
static VtoGameLookup lookup={.heap_id=-1};
static char decoded[VTC_CAPTURE_TEXT_CAP];
#endif

/* This file is optional and explicitly provisioned after build inspection.
 * No automatic self-pinning or extra installer is needed. */
#define PIN_PATH "ux0:data/vitatranslate_offline_trial.pin"
#ifndef VTC_TRIAL_LOCAL_PIN_101
static VtcTrialPin pin;
#endif
static VtcOfflineCapture capture;
static uint8_t sfo_bytes[8192];
static VtcTrialView view;
static uint32_t running, live, display_live, callbacks, drawing, view_lock, paints, site_calls;
static SceUID worker=-1, display_uid=-1, site_uid=-1;
static tai_hook_ref_t display_ref, site_ref;
static VtcFrameGate frame_gate;
static uint32_t nid, offset, seg_base, seg_size;
static int thumb, detail;
static uint8_t signature[16];
static char app_ver[16];
static unsigned ver_source;
static int sfo_rc;
static char module_path[64];
static tai_module_info_t main_tai;
extern void vjo_hooks_observer_0(void);

static unsigned get(const uint32_t *p){return __atomic_load_n(p,__ATOMIC_ACQUIRE);}
static void put(uint32_t *p,unsigned v){__atomic_store_n(p,v,__ATOMIC_RELEASE);}
static int lock(uint32_t *p){uint32_t zero=0;return __atomic_compare_exchange_n(p,&zero,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED);}
static void enter(void){__atomic_add_fetch(&callbacks,1,__ATOMIC_ACQUIRE);}
static void leave(void){__atomic_sub_fetch(&callbacks,1,__ATOMIC_RELEASE);}
static int free_user(void){SceKernelFreeMemorySizeInfo i={0};i.size=sizeof(i);return sceKernelGetFreeMemorySize(&i)<0?-1:i.size_user;}

/* Range validated before every read; never read through a null or unrelated
 * memory mapping. The OS bounds check does not pin a concurrently freed block. */
static unsigned readable(uint32_t addr,unsigned max){
    SceKernelMemBlockInfo m={0};m.size=sizeof(m);
    if(!addr||!max||!VJO_IMPORT_READY(sceKernelGetMemBlockInfoByAddr)||sceKernelGetMemBlockInfoByAddr((void*)(uintptr_t)addr,&m)<0||!(m.access&SCE_KERNEL_MEMORY_ACCESS_R))return 0;
    uintptr_t b=(uintptr_t)m.mappedBase;
    if(addr<b||addr-b>=m.mappedSize)return 0;
    unsigned n=m.mappedSize-(addr-b);return max<n?max:n;
}
static unsigned read_game(void *ud,uint32_t addr,void *dst,unsigned max,unsigned unit){
    (void)ud;if(unit!=1)return 0;
    unsigned n=readable(addr,max);const volatile uint8_t *s=(const volatile uint8_t*)(uintptr_t)addr;
    uint8_t *d=dst;for(unsigned i=0;i<n;i++){d[i]=s[i];if(!d[i])return i+1;}return n;
}

/* Rubi's observer assembly saves all game registers and restores them before
 * continuing through taiHEN. Only slot zero is installed in this trial. */
uintptr_t vjo_hooks_observe(unsigned slot,uint32_t *frame){
    enter();
    const struct _tai_hook_user *cur=(const struct _tai_hook_user*)site_ref;
    const struct _tai_hook_user *next=(const struct _tai_hook_user*)cur->next;
    uintptr_t cont=(uintptr_t)(next?next->func:cur->old);
    if(slot==0&&get(&live)){
        __atomic_add_fetch(&site_calls,1,__ATOMIC_RELAXED);
        frame[15]=seg_base+offset;vtc_capture_hit(&capture,frame,read_game,NULL);
    }
    leave();return cont;
}

static int frame_ok(const SceDisplayFrameBuf *f,VtcFrameKey *key){
    if(!f||!f->base||f->size<sizeof(*f)||f->width!=960||f->height!=544||f->pitch<960||f->pitch>2048||f->pixelformat!=0)return 0;
    SceKernelMemBlockInfo m={0};m.size=sizeof(m);
    if(sceKernelGetMemBlockInfoByAddr(f->base,&m)<0||(m.access&(SCE_KERNEL_MEMORY_ACCESS_R|SCE_KERNEL_MEMORY_ACCESS_W))!=(SCE_KERNEL_MEMORY_ACCESS_R|SCE_KERNEL_MEMORY_ACCESS_W))return 0;
    VtcFrameKey k={(uintptr_t)f->base,(uintptr_t)m.mappedBase,m.mappedSize};
    if(!vtc_frame_bounds(k.base,k.mapped,k.bytes,f->pitch))return 0;
    *key=k;return 1;
}
/* Opaque, bounded drawing only; same submission timing, mapping checks and
 * stability gate as the existing native capture display path. */
static int display_submit(const SceDisplayFrameBuf *f,SceDisplaySetBufSync sync){
    enter();int painted=0;int held=lock(&drawing);
    if(held){
        VtcFrameKey key={0},check={0};
        if(get(&display_live)&&frame_ok(f,&key)){
            SceDisplayFrameBuf fb=*f;
            if(vtc_frame_observe(&frame_gate,key,fb.pitch,(unsigned)sync,sceKernelGetSystemTimeWide())&&lock(&view_lock)){
                if(frame_ok(&fb,&check)&&vtc_frame_key_equal(key,check)&&f->base==fb.base&&f->pitch==fb.pitch&&f->width==fb.width&&f->height==fb.height&&f->pixelformat==fb.pixelformat){vtc_trial_paint(fb.base,fb.pitch,&view);painted=1;}
                else vtc_frame_reset(&frame_gate);
                put(&view_lock,0);
            }
        }else vtc_frame_reset(&frame_gate);
    }
    int rc=TAI_CONTINUE(int,display_ref,f,sync);
    if(held){if(rc<0)vtc_frame_reset(&frame_gate);put(&drawing,0);}
    if(rc>=0&&painted)__atomic_add_fetch(&paints,1,__ATOMIC_RELAXED);
    leave();return rc;
}

#ifndef VTC_TRIAL_LOCAL_PIN_101
static int load_pin(void){
    uint8_t b[VTC_TRIAL_PIN_BYTES+1];memset(&pin,0,sizeof(pin));
    int fd=sceIoOpen(PIN_PATH,SCE_O_RDONLY,0);if(fd<0)return fd;
    unsigned used=0;
    while(used<sizeof(b)){
        int n=sceIoRead(fd,b+used,sizeof(b)-used);
        if(n<0){sceIoClose(fd);return n;}
        if(!n)break;
        if((unsigned)n>sizeof(b)-used){sceIoClose(fd);return -1;}
        used+=(unsigned)n;
    }
    int rc=sceIoClose(fd);if(rc<0)return rc;
    return vtc_trial_pin_parse(&pin,b,used)?0:-1;
}
#endif

static int read_version(const char *path){
    char title[16]={0},version[16]={0};
    int fd=sceIoOpen(path,SCE_O_RDONLY,0);
    if(fd<0)return fd;
    int n=sceIoRead(fd,sfo_bytes,sizeof(sfo_bytes));sceIoClose(fd);
    if(n<=0||(unsigned)n>=sizeof(sfo_bytes))return n<0?n:-1;
    if(vjo_sfo_string(sfo_bytes,n,"APP_VER",version,sizeof(version))||vjo_sfo_string(sfo_bytes,n,"TITLE_ID",title,sizeof(title))||strcmp(title,"PCSG01157"))return -1;
    memcpy(app_ver,version,sizeof(app_ver));return 0;
}
static unsigned preflight(void){
    /* AppMgr already verified the process title at module_start. Metadata
     * access may be denied inside retail games. Keep the installed-version
     * fallback distinct from runtime identity; do not guess an AppMgr ID. */
    sfo_rc=read_version("app0:sce_sys/param.sfo");
    if(sfo_rc<0)sfo_rc=read_version("app0:/sce_sys/param.sfo");
    if(!sfo_rc)ver_source=VTC_VER_RUNTIME;
    else if(!read_version("ux0:patch/PCSG01157/sce_sys/param.sfo"))ver_source=VTC_VER_INSTALLED;
    if(!vtc_trial_candidate(app_ver,ver_source)){detail=-2;return VTC_TRIAL_VERSION;}
    /* The installed patch was externally observed as 01.01. Inspect ONLY
     * its known candidate when metadata is unavailable. A matching explicit
     * build pin remains mandatory before installing a text hook. */
    if(!vtc_capture_init(&capture,"PCSG01157","01.01")){detail=-2;return VTC_TRIAL_VERSION;}
    SceKernelModuleInfo m={0};m.size=sizeof(m);main_tai.size=sizeof(main_tai);
    if(!VJO_IMPORT_READY(taiGetModuleInfo)||!VJO_IMPORT_READY(sceKernelGetModuleInfo)||taiGetModuleInfo(TAI_MAIN_MODULE,&main_tai)<0||sceKernelGetModuleInfo(main_tai.modid,&m)<0||!m.segments[0].vaddr||!m.segments[0].memsz)return VTC_TRIAL_MODULE;
    unsigned l=sceClibStrnlen(m.path,sizeof(m.path));if(l<10||l==sizeof(m.path)||strcmp(m.path+l-9,"eboot.bin")||(m.path[l-10]!='/'&&m.path[l-10]!=':'))return VTC_TRIAL_MODULE;
    nid=main_tai.module_nid;seg_base=(uint32_t)(uintptr_t)m.segments[0].vaddr;seg_size=m.segments[0].memsz;
    unsigned copy=l<sizeof(module_path)-1?l:sizeof(module_path)-1;memcpy(module_path,m.path,copy);module_path[copy]=0;
    offset=vjo_luna_offset(capture.site,seg_base,seg_size);
    if(offset==VJO_LUNA_NO_OFFSET||offset>=seg_size||seg_size-offset<16||seg_base>UINT32_MAX-offset||readable(seg_base+offset,16)!=16)return VTC_TRIAL_RANGE;
    memcpy(signature,(const void*)(uintptr_t)(seg_base+offset),16);
    detail=vtc_probe_check(capture.site,(const uint8_t*)(uintptr_t)seg_base,seg_base,seg_size,&offset,&thumb);
    if(detail!=VJO_PLACE_OK)return VTC_TRIAL_PLACEMENT;
#ifdef VTC_TRIAL_LOCAL_PIN_101
    /* The in-game sandbox refused the data-directory pin read. Only this
     * explicit local build opts in to the manually reviewed immutable pin. */
    return vtc_trial_gate_101(m.path,nid,offset,signature,thumb);
#else
    detail=load_pin();
    return vtc_trial_pin_gate(&pin,nid,offset,signature);
#endif
}
static unsigned install_site(void){
    if(!get(&running)||!vtc_fits(free_user(),0))return VTC_TRIAL_LOW_MEMORY;
    if(readable(seg_base+offset,16)!=16||memcmp(signature,(const void*)(uintptr_t)(seg_base+offset),16))return VTC_TRIAL_PIN_MISMATCH;
#ifdef VTC_TRIAL_LOCAL_PIN_101
    if(vtc_trial_gate_101(module_path,nid,offset,signature,thumb)!=VTC_TRIAL_READY)return VTC_TRIAL_PIN_MISMATCH;
#endif
    if(!VJO_IMPORT_READY(taiHookFunctionOffsetForUser)){detail=-1;return VTC_TRIAL_HOOK_FAILED;}
    site_uid=taiHookFunctionOffset(&site_ref,main_tai.modid,0,offset,thumb,(const void*)vjo_hooks_observer_0);
    if(site_uid<0){detail=site_uid;return VTC_TRIAL_HOOK_FAILED;}
    put(&live,1);return VTC_TRIAL_HOOKED;
}
static void publish(unsigned state){
    static VjoStreamSnap last;VjoStreamSnap s;
    if(vjo_stream_read(&capture.slot,1,0,&s))last=s;
    VtcTrialView local;vtc_trial_view(&local,state,nid,offset,signature,detail,last.hits,last.seq,last.raw,last.n);
    vtc_trial_version(&local,app_ver);
    if(state==VTC_TRIAL_HOOKED){
        size_t p=0;vtc_trial_put(local.line[0],&p,"VT OFFLINE TRIAL / CALLS ");
        vtc_trial_hex(local.line[0],&p,get(&site_calls),8);
    }
    if(!last.n){
        size_t p=0;vtc_trial_put(local.line[5],&p,"SRC ");vtc_trial_put(local.line[5],&p,vtc_trial_ver_source(ver_source));
        vtc_trial_put(local.line[5],&p," / CANDIDATE 01.01");
        p=0;vtc_trial_put(local.line[6],&p,"APP0 RC ");vtc_trial_hex(local.line[6],&p,(uint32_t)sfo_rc,8);
        p=0;vtc_trial_put(local.line[7],&p,"MODULE ");vtc_trial_put(local.line[7],&p,module_path);
    }
#ifdef VTC_TRIAL_LOOKUP
    if(state==VTC_TRIAL_HOOKED){
        static const char *names[]={"IDLE","NO SELECTION","OPEN DENIED","ENGINE ERROR","READY","LOW MEMORY","DB ERROR"};
        size_t p=0;memset(local.line[5],0,5*VTC_TRIAL_COLS);
        vtc_trial_put(local.line[5],&p,"LOOKUP ");vtc_trial_put(local.line[5],&p,lookup.state<=VTO_GAME_DB_ERROR?names[lookup.state]:"UNKNOWN");vtc_trial_put(local.line[5],&p," RC ");vtc_trial_hex(local.line[5],&p,(uint32_t)lookup.detail,8);
        p=0;vtc_trial_put(local.line[6],&p,"SLOTS ");vtc_trial_hex(local.line[6],&p,(uint32_t)lookup.slot_a,8);vtc_trial_put(local.line[6],&p," / ");vtc_trial_hex(local.line[6],&p,(uint32_t)lookup.slot_b,8);
        p=0;vtc_trial_put(local.line[7],&p,"PACK ");vtc_trial_put(local.line[7],&p,lookup.pack);vtc_trial_put(local.line[7],&p," Q ");vtc_trial_hex(local.line[7],&p,lookup.queries,8);
        if(lookup.session.available){VtoReply *r=&lookup.session.shown;p=0;vtc_trial_put(local.line[8],&p,"RESULT ");vtc_trial_hex(local.line[8],&p,(uint32_t)r->status,8);vtc_trial_put(local.line[8],&p," BYTES ");vtc_trial_hex(local.line[8],&p,r->length,4);p=0;for(unsigned i=0;i<r->length&&i<24;i++)vtc_trial_hex(local.line[9],&p,(unsigned char)r->text[i],2);}
    }
#endif
    if(lock(&view_lock)){view=local;put(&view_lock,0);}
}
static int run(SceSize argc,void *args){
    (void)argc;(void)args;
    sceKernelDelayThread(1500000);
    if(!get(&running))return 0;
    unsigned state=VTC_TRIAL_START,ready_at=0,ticks=0;publish(state);
    display_uid=taiHookFunctionImport(&display_ref,TAI_MAIN_MODULE,0x4FAACD11,0x7A410B64,display_submit);
    if(display_uid<0)return 0;
    put(&display_live,1);
    while(get(&running)){
        /* Never activate the text site before the status path has successfully
         * drawn multiple frames. The unpinned build cannot reach READY. */
        if(state==VTC_TRIAL_START&&get(&paints)>=3){state=preflight();ready_at=get(&paints);}
        else if(state==VTC_TRIAL_READY&&get(&paints)-ready_at>=3){state=install_site();
#ifdef VTC_TRIAL_LOOKUP
            if(state==VTC_TRIAL_HOOKED)vto_game_open(&lookup,VOU_ROOT,"PCSG01157",1);
#endif
        }
#ifdef VTC_TRIAL_LOOKUP
        if(state==VTC_TRIAL_HOOKED&&lookup.state==VTO_GAME_READY){size_t n=vtc_capture_poll(&capture,decoded,sizeof(decoded));if(n)vto_game_line(&lookup,decoded,n);}
#endif
        if(state==VTC_TRIAL_HOOKED&&++ticks%10==0&&!vtc_fits(free_user(),0)){
            put(&live,0);state=VTC_TRIAL_LOW_MEMORY;
#ifdef VTC_TRIAL_LOOKUP
            vto_game_close(&lookup);
#endif
        }
        publish(state);sceKernelDelayThread(100000);
    }
    #ifdef VTC_TRIAL_LOOKUP
    vto_game_close(&lookup);
    #endif
    return 0;
}
int module_start(SceSize argc,const void *args){
    (void)argc;(void)args;char title[16]={0};
    if(!VJO_IMPORT_READY(sceAppMgrAppParamGetString)||sceAppMgrAppParamGetString(sceKernelGetProcessId(),12,title,sizeof(title))<0||strcmp(title,"PCSG01157")||!vtc_fits(free_user(),32*1024))return SCE_KERNEL_START_NO_RESIDENT;
    vtc_trial_view(&view,VTC_TRIAL_START,0,0,NULL,0,0,0,NULL,0);put(&running,1);
    worker=sceKernelCreateThread("vtTrial",run,0x10000100,
#ifdef VTC_TRIAL_LOOKUP
        96*1024,
#else
        32*1024,
#endif
        0,0,0);
    if(worker<0)return SCE_KERNEL_START_NO_RESIDENT;
    if(sceKernelStartThread(worker,0,0)<0){sceKernelDeleteThread(worker);worker=-1;return SCE_KERNEL_START_NO_RESIDENT;}
    return SCE_KERNEL_START_SUCCESS;
}
int module_stop(SceSize argc,const void *args){
    (void)argc;(void)args;put(&running,0);put(&live,0);put(&display_live,0);
    if(worker>=0){unsigned t=3000000;if(sceKernelWaitThreadEnd(worker,0,&t)<0||sceKernelDeleteThread(worker)<0)return SCE_KERNEL_STOP_FAIL;worker=-1;}
    put(&live,0);put(&display_live,0);
    /* Stop new work before releasing either hook; preserve residency on a
     * release failure. Like upstream, allow a grace period for the observer
     * prologue/epilogue. This is not proof of race-free hardware teardown. */
    if(get(&callbacks))return SCE_KERNEL_STOP_FAIL;
    if(site_uid>=0){if(taiHookRelease(site_uid,site_ref)<0)return SCE_KERNEL_STOP_FAIL;site_uid=-1;}
    if(display_uid>=0){if(taiHookRelease(display_uid,display_ref)<0)return SCE_KERNEL_STOP_FAIL;display_uid=-1;}
    sceKernelDelayThread(2000);
    return get(&callbacks)?SCE_KERNEL_STOP_FAIL:SCE_KERNEL_STOP_SUCCESS;
}
