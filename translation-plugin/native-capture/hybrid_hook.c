#include "hybrid_hook.h"
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <taihen.h>
#include "../offline-hook-probe/capture_core.h"
#include "../offline-hook-probe/trial_version.h"
#include "../offline-hook-probe/trial_pin_101.h"
#include "sfo.h"
#include "vjo_import.h"

typedef char VthCaptureSize[(VTH_CAPTURE_CAP==VTC_CAPTURE_TEXT_CAP)?1:-1];
static VtcOfflineCapture capture;
static tai_hook_ref_t ref;
static SceUID uid=-1;
static uint32_t live,callbacks,base,offset;
static uint8_t sfo[8192];
extern void vjo_hooks_observer_0(void);
static unsigned readable(uint32_t addr,unsigned max){
    SceKernelMemBlockInfo m={0};m.size=sizeof(m);
    if(!addr||!max||!VJO_IMPORT_READY(sceKernelGetMemBlockInfoByAddr)||sceKernelGetMemBlockInfoByAddr((void*)(uintptr_t)addr,&m)<0||!(m.access&SCE_KERNEL_MEMORY_ACCESS_R))return 0;
    uintptr_t b=(uintptr_t)m.mappedBase;if(addr<b||addr-b>=m.mappedSize)return 0;
    unsigned n=m.mappedSize-(addr-b);return max<n?max:n;
}
static unsigned read_game(void *ud,uint32_t addr,void *dst,unsigned max,unsigned unit){
    (void)ud;if(unit!=1)return 0;unsigned n=readable(addr,max);const volatile uint8_t *s=(const volatile uint8_t*)(uintptr_t)addr;
    uint8_t *d=dst;for(unsigned i=0;i<n;i++){d[i]=s[i];if(!d[i])return i+1;}return n;
}
uintptr_t vjo_hooks_observe(unsigned slot,uint32_t *frame){
    __atomic_add_fetch(&callbacks,1,__ATOMIC_ACQUIRE);
    const struct _tai_hook_user *cur=(const struct _tai_hook_user*)ref;
    const struct _tai_hook_user *next=(const struct _tai_hook_user*)cur->next;
    uintptr_t cont=(uintptr_t)(next?next->func:cur->old);
    if(slot==0&&__atomic_load_n(&live,__ATOMIC_ACQUIRE)){frame[15]=base+offset;vtc_capture_hit(&capture,frame,read_game,0);}
    __atomic_sub_fetch(&callbacks,1,__ATOMIC_RELEASE);return cont;
}
static int version(const char *path,char *out){
    char title[16]={0};int fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return fd;
    int n=sceIoRead(fd,sfo,sizeof(sfo));sceIoClose(fd);
    if(n<=0||(unsigned)n>=sizeof(sfo)||vjo_sfo_string(sfo,n,"APP_VER",out,16)||vjo_sfo_string(sfo,n,"TITLE_ID",title,sizeof(title))||strcmp(title,"PCSG01157"))return -1;
    return 0;
}
int vth_site_open(const char *title){
    if(uid>=0)return VTH_SITE_BUSY;
    if(!title||strcmp(title,"PCSG01157"))return VTH_SITE_UNSUPPORTED;
    char actual[16]={0};if(!VJO_IMPORT_READY(sceAppMgrAppParamGetString)||sceAppMgrAppParamGetString(sceKernelGetProcessId(),12,actual,sizeof(actual))<0||memcmp(actual,"PCSG01157",10))return VTH_SITE_UNSUPPORTED;
    char app_ver[16]={0};unsigned source=0;
    if(!version("app0:sce_sys/param.sfo",app_ver)||!version("app0:/sce_sys/param.sfo",app_ver))source=VTC_VER_RUNTIME;
    else if(!version("ux0:patch/PCSG01157/sce_sys/param.sfo",app_ver))source=VTC_VER_INSTALLED;
    if(!vtc_trial_candidate(app_ver,source)||!vtc_capture_init(&capture,title,"01.01"))return VTH_SITE_PIN;
    SceKernelModuleInfo m={0};m.size=sizeof(m);tai_module_info_t t={0};t.size=sizeof(t);
    if(!VJO_IMPORT_READY(taiGetModuleInfo)||!VJO_IMPORT_READY(sceKernelGetModuleInfo)||taiGetModuleInfo(TAI_MAIN_MODULE,&t)<0||sceKernelGetModuleInfo(t.modid,&m)<0||!m.segments[0].vaddr||!m.segments[0].memsz)return VTH_SITE_PIN;
    if(sceClibStrnlen(m.path,sizeof(m.path))==sizeof(m.path))return VTH_SITE_PIN;
    base=(uint32_t)(uintptr_t)m.segments[0].vaddr;uint32_t size=m.segments[0].memsz;
    offset=vjo_luna_offset(capture.site,base,size);
    if(offset==VJO_LUNA_NO_OFFSET||offset>=size||size-offset<16||base>UINT32_MAX-offset||readable(base+offset,16)!=16)return VTH_SITE_PIN;
    uint8_t signature[16];memcpy(signature,(const void*)(uintptr_t)(base+offset),16);
    int thumb;uint32_t checked=offset;
    if(vtc_probe_check(capture.site,(const uint8_t*)(uintptr_t)base,base,size,&checked,&thumb)!=VJO_PLACE_OK||checked!=offset||vtc_trial_gate_101(m.path,t.module_nid,offset,signature,thumb)!=VTC_TRIAL_READY)return VTH_SITE_PIN;
    if(readable(base+offset,16)!=16||memcmp(signature,(const void*)(uintptr_t)(base+offset),16)||!VJO_IMPORT_READY(taiHookFunctionOffsetForUser))return VTH_SITE_PIN;
    uid=taiHookFunctionOffset(&ref,t.modid,0,offset,thumb,(const void*)vjo_hooks_observer_0);
    if(uid<0)return VTH_SITE_INSTALL;
    __atomic_store_n(&live,1,__ATOMIC_RELEASE);return VTH_SITE_ACTIVE;
}
size_t vth_site_poll(char *out,size_t cap){if(!__atomic_load_n(&live,__ATOMIC_ACQUIRE))return 0;return vtc_capture_poll(&capture,out,cap);}
int vth_site_close(void){
    __atomic_store_n(&live,0,__ATOMIC_RELEASE);
    if(__atomic_load_n(&callbacks,__ATOMIC_ACQUIRE))return VTH_SITE_BUSY;
    if(uid>=0){if(taiHookRelease(uid,ref)<0)return VTH_SITE_BUSY;uid=-1;}
    sceKernelDelayThread(2000);return __atomic_load_n(&callbacks,__ATOMIC_ACQUIRE)?VTH_SITE_BUSY:VTH_SITE_OFF;
}
