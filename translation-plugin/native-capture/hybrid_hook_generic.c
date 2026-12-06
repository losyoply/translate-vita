/* Profile-driven native table-site engine. Based on pinned Rubi site capture,
 * placement, stream and profile interfaces (GPL-3.0). No CALL discovery or
 * OCR worker; only validated sites and bounded text copies. */
#include "hybrid_hook.h"
#include "hook_site_core.h"
#include "hook_profile.h"
#include "hook_stream.h"
#include "hook_catalog.h"
#include "../hook-profiles/custom_profile.h"
#include "../offline-db/broker_client.h"
#include "sfo.h"
#include "vjo_import.h"
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <taihen.h>
#include <bearssl.h>

#define SITES 8u
typedef struct {const VjoLunaSite *luna;const VjoPlaceVerified *ver;uint32_t address;SceUID uid;tai_hook_ref_t ref;} Site;
static Site sites[SITES];static VjoStreamSlot slots[SITES];static VjoStreamClock clock;
static VjoHookProfile profile;
static uint8_t scratch[VJO_STREAM_RAW],sfo[8192],sc3[VJO_SC3_MAX_BYTES];
static unsigned nsites,custom,sc3_count;static uint32_t live,callbacks,scratch_lock,seen;
static int opened;
extern void vjo_hooks_observer_0(void),vjo_hooks_observer_1(void),vjo_hooks_observer_2(void),vjo_hooks_observer_3(void),vjo_hooks_observer_4(void),vjo_hooks_observer_5(void),vjo_hooks_observer_6(void),vjo_hooks_observer_7(void);
static void (*const observers[SITES])(void)={vjo_hooks_observer_0,vjo_hooks_observer_1,vjo_hooks_observer_2,vjo_hooks_observer_3,vjo_hooks_observer_4,vjo_hooks_observer_5,vjo_hooks_observer_6,vjo_hooks_observer_7};
static unsigned readable(uint32_t addr,unsigned max){
    SceKernelMemBlockInfo m={0};m.size=sizeof(m);
    if(!addr||!max||!VJO_IMPORT_READY(sceKernelGetMemBlockInfoByAddr)||sceKernelGetMemBlockInfoByAddr((void*)(uintptr_t)addr,&m)<0||!(m.access&SCE_KERNEL_MEMORY_ACCESS_R))return 0;
    uintptr_t b=(uintptr_t)m.mappedBase;if(addr<b||addr-b>=m.mappedSize)return 0;
    unsigned n=m.mappedSize-(addr-b);return max<n?max:n;
}
static unsigned read_game(void *ud,uint32_t addr,void *dst,unsigned max,unsigned unit){
    (void)ud;if(!dst||unit>VJO_HOOK_READ_SPAN)return 0;unsigned n=readable(addr,max);if(!unit&&n!=max)return 0;
    const volatile uint8_t *s=(const volatile uint8_t*)(uintptr_t)addr;uint8_t *d=dst;
    if(unit==2){n&=~1u;for(unsigned i=0;i<n;i+=2){d[i]=s[i];d[i+1]=s[i+1];if(!(d[i]|d[i+1]))return i+2;}}
    else for(unsigned i=0;i<n;i++){d[i]=s[i];if(unit==1&&!d[i])return i+1;}
    return n;
}
uintptr_t vjo_hooks_observe(unsigned slot,uint32_t *frame){
    __atomic_add_fetch(&callbacks,1,__ATOMIC_ACQUIRE);
    Site *s=&sites[slot&(SITES-1)];const struct _tai_hook_user *cur=(const struct _tai_hook_user*)s->ref;
    const struct _tai_hook_user *next=(const struct _tai_hook_user*)cur->next;uintptr_t cont=(uintptr_t)(next?next->func:cur->old);
    if(__atomic_load_n(&live,__ATOMIC_ACQUIRE)&&slot<nsites){uint32_t expect=0;
        if(__atomic_compare_exchange_n(&scratch_lock,&expect,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){
            unsigned enc=0;frame[15]=s->address;
            unsigned n=vt_site_capture(s->luna,s->ver,frame,read_game,0,scratch,sizeof(scratch),&enc);
            if(n)vjo_stream_offer(&slots[slot],&clock,scratch,n,enc);
            __atomic_store_n(&scratch_lock,0,__ATOMIC_RELEASE);
        }
    }
    __atomic_sub_fetch(&callbacks,1,__ATOMIC_RELEASE);return cont;
}
static uint16_t parse_version(int n,const char *title){
    char t[16]={0},v[16]={0};
    if(n<=0||(unsigned)n>=sizeof(sfo)||vjo_sfo_string(sfo,n,"APP_VER",v,sizeof(v))||vjo_sfo_string(sfo,n,"TITLE_ID",t,sizeof(t))||strcmp(t,title)||strlen(v)!=5||v[2]!='.')return 0;
    unsigned a=0;for(unsigned i=0;i<5;i++){if(i==2)continue;if(v[i]<'0'||v[i]>'9')return 0;a=(a<<4)|(unsigned)(v[i]-'0');}return (uint16_t)a;
}
static uint16_t version(const char *path,const char *title){int fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return 0;int n=sceIoRead(fd,sfo,sizeof(sfo));sceIoClose(fd);return parse_version(n,title);}
static uint16_t loaded_version(const char *module,const char *title){
    const char *prefix[]={"ux0:/app/","ux0:/patch/","ur0:/app/","gro0:/app/"};
    const char *alt[]={"ux0:app/","ux0:patch/","ur0:app/","gro0:app/"};
    for(unsigned i=0;i<4;i++)for(unsigned j=0;j<2;j++){
        const char *p=j?alt[i]:prefix[i];size_t n=strlen(p);
        if(!strncmp(module,p,n)&&!strncmp(module+n,title,9)&&!strcmp(module+n+9,"/eboot.bin")){
            char path[96];memcpy(path,module,n+10);memcpy(path+n+10,"sce_sys/param.sfo",sizeof("sce_sys/param.sfo"));
            uint16_t v=version(path,title);return v?v:parse_version(vtb_client_sfo(i,sfo,sizeof(sfo)),title);
        }
    }
    if(!strcmp(module,"app0:eboot.bin")||!strcmp(module,"app0:/eboot.bin")){
        uint16_t v=version("app0:sce_sys/param.sfo",title);return v?v:version("app0:/sce_sys/param.sfo",title);
    }
    return 0; /* Do not guess a version from an unrelated installed patch. */
}
static int digest_equal(const void *p,unsigned n,const uint8_t *expected){br_sha256_context h;uint8_t d[32];br_sha256_init(&h);br_sha256_update(&h,p,n);br_sha256_out(&h,d);return !memcmp(d,expected,32);}
static int load_profile(const char *title){
    custom=0;int n=vtb_client_profile(1,profile.raw,sizeof(profile.raw));
    if(n>0){custom=1;if(!vt_custom_valid(profile.raw,(unsigned)n,title))return 0;}
    else {if(n!=VTB_NO_SELECTION)return 0;const VtHookEntry *e=vt_hook_find(title);if(!e||(!e->ported&&!e->verified))return 0;
        n=vtb_client_profile(0,profile.raw,sizeof(profile.raw));if(n<=0||!digest_equal(profile.raw,(unsigned)n,e->sha256))return 0;}
    return vjo_hook_profile_parse(&profile,title,(unsigned)n);
}
static int range(uint32_t base,uint32_t size,uint32_t off){return off<size&&size-off>=16&&base<=UINT32_MAX-off&&readable(base+off,16)==16;}
static int install(SceUID mod,uint32_t base,uint32_t size,uint32_t off,int thumb,const VjoLunaSite *l,const VjoPlaceVerified *v,const uint8_t *snapshot){
    if(nsites>=SITES||!range(base,size,off)||memcmp(snapshot,(const void*)(uintptr_t)(base+off),16))return 0;
    for(unsigned i=0;i<nsites;i++){uint32_t a=sites[i].address,b=base+off;if(a>=b?a-b<16:b-a<16)return 0;}
    unsigned i=nsites;Site *s=&sites[i];s->luna=l;s->ver=v;s->address=base+off;
    slots[i].kind=VJO_STREAM_KIND_SITE;slots[i].key=off+1;slots[i].site=l;
    s->uid=taiHookFunctionOffset(&s->ref,mod,0,off,thumb,(const void*)observers[i]);
    if(s->uid<0){slots[i].key=0;return 0;}nsites++;return 1;
}
int vth_site_open(const char *title){
    if(opened)return VTH_SITE_BUSY;
    if(!vt_profile_title(title)||!VJO_IMPORT_READY(sceAppMgrAppParamGetString)||!VJO_IMPORT_READY(sceKernelGetMemBlockInfoByAddr)||!VJO_IMPORT_READY(taiGetModuleInfo)||!VJO_IMPORT_READY(sceKernelGetModuleInfo)||!VJO_IMPORT_READY(taiHookFunctionOffsetForUser))return VTH_SITE_UNSUPPORTED;
    char actual[16]={0};if(sceAppMgrAppParamGetString(sceKernelGetProcessId(),12,actual,sizeof(actual))<0||strcmp(actual,title))return VTH_SITE_UNSUPPORTED;
    SceKernelModuleInfo m={0};m.size=sizeof(m);tai_module_info_t t={0};t.size=sizeof(t);
    if(taiGetModuleInfo(TAI_MAIN_MODULE,&t)<0||sceKernelGetModuleInfo(t.modid,&m)<0||!m.segments[0].vaddr||!m.segments[0].memsz)return VTH_SITE_PIN;
    size_t len=sceClibStrnlen(m.path,sizeof(m.path));if(len<10||len==sizeof(m.path)||strcmp(m.path+len-9,"eboot.bin")||(m.path[len-10]!='/'&&m.path[len-10]!=':'))return VTH_SITE_PIN;
    uint16_t appv=loaded_version(m.path,title);
    if(!load_profile(title)){vjo_hook_profile_clear();return VTH_SITE_UNSUPPORTED;}
    opened=1;nsites=0;seen=0;sc3_count=0;memset(slots,0,sizeof(slots));memset(&clock,0,sizeof(clock));for(unsigned i=0;i<SITES;i++)sites[i].uid=-1;
    const VjoSc3Pin *pin=vjo_sc3_pin(title);
    if(!custom&&pin&&pin->bytes<=sizeof(sc3)&&!vtb_client_sc3(sc3,pin->bytes)&&digest_equal(sc3,pin->bytes,pin->sha256))sc3_count=(pin->bytes-VJO_SC3_HEADER)/2;
    uint32_t base=(uint32_t)(uintptr_t)m.segments[0].vaddr,size=m.segments[0].memsz;const uint8_t *code=(const uint8_t*)(uintptr_t)base;
    for(unsigned i=0;i<profile.nv;i++){
        const VjoPlaceVerified *v=&profile.verified[i];uint32_t off=v->off;
        if(!range(base,size,off)||!vjo_place_verified_version(v,appv)||(custom&&(!appv||appv!=v->app_ver))||(v->encoding==VJO_HOOK_ENC_SC3&&!sc3_count))continue;
        uint8_t sig[16];memcpy(sig,code+off,16);
        if(vjo_place_check_verified(v,code,size,base,t.module_nid)!=VJO_PLACE_OK)continue;
        if(custom&&vjo_place_check(code,size,base,off,v->thumb)!=VJO_PLACE_OK)continue;
        const VjoLunaSite *same=vjo_luna_site_at(profile.luna,profile.nl,off,appv,base,size);
        install(t.modid,base,size,off,v->thumb,same,v,sig);
    }
    for(unsigned i=0;i<profile.nl;i++){
        const VjoLunaSite *l=&profile.luna[i];uint32_t off=vjo_luna_offset(l,base,size);
        if(!appv||!vjo_luna_ported(l)||!vjo_luna_version_ok(profile.luna,profile.nl,l,appv)||off==VJO_LUNA_NO_OFFSET||!range(base,size,off))continue;
        uint8_t sig[16];memcpy(sig,code+off,16);int thumb=vjo_place_isa(sig,16,l->addr);
        if(thumb<0||vjo_place_check(code,size,base,off,thumb)!=VJO_PLACE_OK)continue;
        install(t.modid,base,size,off,thumb,l,0,sig);
    }
    if(!nsites){opened=0;vjo_hook_profile_clear();return VTH_SITE_PIN;}
    __atomic_store_n(&live,1,__ATOMIC_RELEASE);return VTH_SITE_ACTIVE;
}
size_t vth_site_poll(char *out,size_t cap){
    if(!out||cap<VTH_CAPTURE_CAP||!__atomic_load_n(&live,__ATOMIC_ACQUIRE))return 0;
    VjoStreamSnap best={0},s;unsigned slot=0;
    for(unsigned i=0;i<nsites;i++)if(vjo_stream_read(&slots[i],i+1,0,&s)&&s.seq&&(int32_t)(s.seq-seen)>0&&(!best.seq||(int32_t)(s.seq-best.seq)>0)){best=s;slot=i;}
    if(!best.seq)return 0;
    seen=best.seq;const Site *site=&sites[slot];size_t n=0;
    if(best.encoding==VJO_HOOK_ENC_SC3){unsigned dialect=0;if(site->ver&&sc3_count&&vjo_place_sc3(site->ver->read,&dialect))n=vjo_sc3_decode(sc3+VJO_SC3_HEADER,sc3_count,best.raw,best.n,out,cap,dialect);}
    else if(site->ver&&site->ver->filter)n=vjo_luna_text_filter(site->luna,site->ver->filter,site->ver->encoding,best.raw,best.n,best.encoding,out,cap);
    else if(site->luna)n=vjo_luna_text(site->luna,best.raw,best.n,best.encoding,out,cap);
    else n=vjo_hook_decode(best.encoding,best.raw,best.n,out,cap,0);
    return n?vjo_hook_clean(out,n):0;
}
int vth_site_close(void){
    __atomic_store_n(&live,0,__ATOMIC_RELEASE);if(!opened)return VTH_SITE_OFF;
    if(__atomic_load_n(&callbacks,__ATOMIC_ACQUIRE))return VTH_SITE_BUSY;
    for(unsigned i=0;i<nsites;i++)if(sites[i].uid>=0){if(taiHookRelease(sites[i].uid,sites[i].ref)<0)return VTH_SITE_BUSY;sites[i].uid=-1;}
    sceKernelDelayThread(2000);if(__atomic_load_n(&callbacks,__ATOMIC_ACQUIRE))return VTH_SITE_BUSY;
    nsites=0;opened=0;vjo_hook_profile_clear();return VTH_SITE_OFF;
}
