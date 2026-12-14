/* Profile-driven native table-site engine. Based on pinned Rubi site capture,
 * placement, stream and profile interfaces (GPL-3.0). Rubi CALL source is
 * fallback-only; no OCR dependency. Verified game-specific sources have
 * separate identity and instruction guards. */
#include "hybrid_hook.h"
#include "hook_site_core.h"
#include "haruka_color.h"
#include "fragment_queue.h"
#include "hook_profile.h"
#include "hook_stream.h"
#include "hybrid_call_select.h"
#include "call_event_trial.h"
#include "call_filter_match.h"
#include "call_prefilter.h"
#include "voice_frame.h"
#include "stride_record.h"
#include "stride_glyph_map.h"
#include "mono_aot_00708.h"
#include "mono_dialogue_00708.h"
#include "pcsg00510_source.h"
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
typedef struct {const VjoLunaSite *luna;const VjoPlaceVerified *ver;uint32_t address;SceUID uid;tai_hook_ref_t ref;unsigned haruka_color;} Site;
static Site sites[SITES];static VjoStreamSlot slots[SITES];static VjoStreamClock clock;
static VjoHookProfile profile;
static uint8_t scratch[VJO_STREAM_RAW],sfo[8192],sc3[VJO_SC3_MAX_BYTES];
static unsigned nsites,custom,sc3_count;static uint32_t live,callbacks,scratch_lock,seen;
static int opened;
static unsigned fragment_mode;
static VtfQueue fragment_queue;
/* Built-in, exact-build Mono dialogue capture. Custom profiles take priority. */
static VmdCapture mono_capture;
static unsigned mono_mode,mono_gap;
static uint8_t mono_raw[VMD_UNITS*2u];
static VmaResult mono_aot;
/* CALL observation adapted from pinned Rubi game_ocr/hooks.c
 * (EUPL-1.2 upstream; see third-party notices). */
#define CALL_SLOTS VT_CALL_SLOTS
enum { C_MEMCPY,C_STRCPY,C_STRNCPY,C_MEMMOVE,C_CLIB_MEMCPY,C_CLIB_STRNCPY,C_STRLCPY,C_STRNLEN,C_IMPORTS };
static VjoStreamSlot call_slots[CALL_SLOTS];
static VjoStreamClock call_clock;
static tai_hook_ref_t call_ref[C_IMPORTS];
static SceUID call_uid[C_IMPORTS];
static unsigned call_count;
static uint32_t call_base,call_size;
static unsigned call_mode;
static VtCallLearning learning;
static VjoStreamSnap call_pending[CALL_SLOTS];
/* Only verified event builds change the ordinary selector. Other CALL
 * titles reuse the bounded queue for short candidates of the learned caller. */
static unsigned call_events,call_short_proof;
static uint32_t short_caller;
static VtCallFilters call_filters;
static VeQueue event_queue;
static VeConsensus event_consensus;
static VeSingle event_single;
static VeEvent event_raw;
static char event_key[VTH_CAPTURE_CAP];
static uint32_t event_ms;
static unsigned stride_mode,stride_seen;
static unsigned voice_mode;
static VtsrLatest stride_latest;
/* Worker-owned stable sample; callbacks only update the observed pointer.
 * Exact-build source is never mixed with historical CALL selection. */
static unsigned watch_enabled,watch_ptr;
static VtwRange watch_ranges[4];
static VtwStable watch_sample;
static uint64_t watch_next;
static unsigned read_game(void *,uint32_t,void *,unsigned,unsigned);
static unsigned readable(uint32_t,unsigned);
static void watch_note(uint32_t caller,const void *source){
    if(!__atomic_load_n(&live,__ATOMIC_ACQUIRE)||!watch_enabled||caller<call_base||caller-call_base!=VT510_CALLER)return;
    uint32_t ptr=(uint32_t)(uintptr_t)source;
    unsigned bound=vtw_bound(watch_ranges,4,ptr,VJO_STREAM_RAW);
    __atomic_store_n(&watch_ptr,bound?ptr:0,__ATOMIC_RELEASE);
}
static void watch_step(void){
    uint64_t now=sceKernelGetSystemTimeWide();if(now<watch_next)return;watch_next=now+30000u;
    uint32_t ptr=__atomic_load_n(&watch_ptr,__ATOMIC_ACQUIRE);
    unsigned bound=vtw_bound(watch_ranges,4,ptr,VJO_STREAM_RAW);
    if(!bound){vtw_sample(&watch_sample,0,0,0);return;}
    uint8_t buf[VJO_STREAM_RAW];unsigned n=read_game(0,ptr,buf,bound,1);
    if(!n||n>bound||buf[n-1]||n<3){vtw_sample(&watch_sample,0,0,0);return;}
    n--;
    if(ptr!=__atomic_load_n(&watch_ptr,__ATOMIC_ACQUIRE)||!vjo_place_text_prefilter(buf,n)){vtw_sample(&watch_sample,0,0,0);return;}
    vtw_sample(&watch_sample,ptr,buf,n);
}
static void call_hit(const void *ptr,size_t written,int mem,uint32_t caller,unsigned kind){
    const uint8_t *p=ptr;
    unsigned encoding=VJO_HOOK_ENC_AUTO;
    if(!__atomic_load_n(&live,__ATOMIC_ACQUIRE)||!p||!written||
       (mem&&written>VJO_STREAM_RAW)||caller<call_base||caller-call_base>=call_size)return;
    if(watch_enabled)return; /* Do not retain historical candidates. */
    /* The voice tag contains an interior NUL. Slice only a complete record
     * from this verified memcpy caller before the generic NUL scan. */
    if(voice_mode&&mem&&kind==C_MEMCPY&&caller-call_base==VTV_CALLER){
        unsigned off=0,len=0;
        if(vtv_frame(p,written,&off,&len)){p+=off;written=len;encoding=VJO_HOOK_ENC_CP932;}
    }
    unsigned lim=written>VJO_STREAM_RAW?VJO_STREAM_RAW:(unsigned)written,n=0;
    while(n<lim&&p[n])n++;
    if(!n||(!mem&&n==lim))return;
    unsigned weak=voice_mode?0:vt_call_short_kind(&call_filters,p,n);
    if(!weak&&(n<4||!vt_call_prefilter(&call_filters,p,n)))return;
    uint32_t key=caller-call_base;
    if(weak&&!call_events&&key!=__atomic_load_n(&short_caller,__ATOMIC_ACQUIRE))return;
    if(vjo_place_pointer_array(p,n)||(mem&&n<lim&&vjo_place_pointer_array(p,lim)))return;
    if(call_events||weak){
        uint32_t seq=0;
        if(!call_events){seq=__atomic_add_fetch(&call_clock.clock,1u,__ATOMIC_RELAXED);if(!seq)seq=__atomic_add_fetch(&call_clock.clock,1u,__ATOMIC_RELAXED);}
        ve_offer_ex(&event_queue,key,__atomic_load_n(&event_ms,__ATOMIC_RELAXED),p,n,weak,seq);
    }
    else vjo_stream_offer_caller(call_slots,CALL_SLOTS,&call_clock,caller,p,n,encoding);
}
#define C_ENTER() __atomic_add_fetch(&callbacks,1,__ATOMIC_ACQUIRE)
#define C_LEAVE() __atomic_sub_fetch(&callbacks,1,__ATOMIC_RELEASE)
#define C_RET() ((uint32_t)(uintptr_t)__builtin_return_address(0))
#define C_COPY(name,idx,typ,ismem) \
static void *name(void *d,const void *s,typ n){C_ENTER();void *r=TAI_CONTINUE(void*,call_ref[idx],d,s,n);uint32_t caller=C_RET();watch_note(caller,s);if(stride_mode){if(idx==C_MEMCPY&&__atomic_load_n(&live,__ATOMIC_ACQUIRE)&&caller>=call_base&&caller-call_base==VTSR_CALLER&&VTSR_CALLER<call_size)vtsr_offer(&stride_latest,d,n);}else call_hit(d,n,ismem,caller,idx);C_LEAVE();return r;}
C_COPY(c_memcpy,C_MEMCPY,size_t,1)
C_COPY(c_memmove,C_MEMMOVE,size_t,1)
C_COPY(c_clib_memcpy,C_CLIB_MEMCPY,SceSize,1)
#define C_STRN(name,idx,typ) \
static char *name(char *d,const char *s,typ n){C_ENTER();char *r=TAI_CONTINUE(char*,call_ref[idx],d,s,n);uint32_t caller=C_RET();watch_note(caller,s);call_hit(d,n,0,caller,idx);C_LEAVE();return r;}
C_STRN(c_strncpy,C_STRNCPY,size_t)
C_STRN(c_clib_strncpy,C_CLIB_STRNCPY,SceSize)
static char *c_strcpy(char *d,const char *s){C_ENTER();char *r=TAI_CONTINUE(char*,call_ref[C_STRCPY],d,s);uint32_t caller=C_RET();watch_note(caller,s);call_hit(d,VJO_STREAM_RAW,0,caller,C_STRCPY);C_LEAVE();return r;}
static SceSize c_strlcpy(char *d,const char *s,SceSize cap){C_ENTER();SceSize r=TAI_CONTINUE(SceSize,call_ref[C_STRLCPY],d,s,cap);if(cap)call_hit(d,r<cap?r+1:cap,0,C_RET(),C_STRLCPY);C_LEAVE();return r;}
static SceSize c_strnlen(const char *s,SceSize max){C_ENTER();SceSize r=TAI_CONTINUE(SceSize,call_ref[C_STRNLEN],s,max);if(r<max)call_hit(s,r+1,0,C_RET(),C_STRNLEN);C_LEAVE();return r;}
static const struct{uint32_t lib,nid;const void *fn;} call_imports[C_IMPORTS]={
    {0xBE43BB07u,0x7205BFDBu,c_memcpy},{0xBE43BB07u,0x85B924B7u,c_strcpy},
    {0xBE43BB07u,0x9F87712Du,c_strncpy},{0xBE43BB07u,0xAF5C218Du,c_memmove},
    {0xCAE9ACE6u,0x14E9DBD7u,c_clib_memcpy},{0xCAE9ACE6u,0xC458D60Au,c_clib_strncpy},
    {0xCAE9ACE6u,0x2CDFCD1Cu,c_strlcpy},{0xCAE9ACE6u,0xAC595E68u,c_strnlen}
};
static unsigned call_open(const char *module,uint32_t base,uint32_t size){
    if(!VJO_IMPORT_READY(taiHookFunctionImportForUser))return 0;
    memset(call_slots,0,sizeof(call_slots));memset(&call_clock,0,sizeof(call_clock));memset(&learning,0,sizeof(learning));
    memset(&event_queue,0,sizeof(event_queue));memset(&event_consensus,0,sizeof(event_consensus));memset(&event_single,0,sizeof(event_single));
    __atomic_store_n(&short_caller,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&event_ms,(uint32_t)(sceKernelGetSystemTimeWide()/1000u),__ATOMIC_RELAXED);
    call_count=0;call_base=base;call_size=size;
    for(unsigned i=0;i<CALL_SLOTS;i++)call_slots[i].kind=2u;
    for(unsigned i=0;i<C_IMPORTS;i++){
        if(stride_mode&&i!=C_MEMCPY){call_uid[i]=-1;continue;}
        call_uid[i]=taiHookFunctionImport(&call_ref[i],module,call_imports[i].lib,call_imports[i].nid,call_imports[i].fn);
        if(call_uid[i]>=0)call_count++;
    }
    return call_count;
}
int vth_call_active(void){return __atomic_load_n(&call_mode,__ATOMIC_ACQUIRE)!=0;}
static size_t call_match_snap(const VjoStreamSnap *s,char *out,size_t cap,VthCallMatch match,void *ctx){
    return vt_call_filter_match(&call_filters,s->raw,s->n,s->encoding,out,cap,match,ctx);
}
static size_t call_event_poll(char *out,size_t cap,VthCallMatch match,void *ctx){
    uint32_t now=(uint32_t)(sceKernelGetSystemTimeWide()/1000u);size_t picked_n=0;
    __atomic_store_n(&event_ms,now,__ATOMIC_RELAXED);
    for(unsigned i=0;i<VE_QUEUE&&ve_take(&event_queue,&event_raw);i++){
        if((uint32_t)(now-event_raw.ms)>VE_MAX_AGE)continue;
        if(event_raw.weak&&!vt_call_short_verified(&call_filters,event_raw.raw,event_raw.n))continue;
        size_t n=vt_call_filter_match(&call_filters,event_raw.raw,event_raw.n,VJO_HOOK_ENC_AUTO,event_key,sizeof(event_key),match,ctx);
        if(!n||n>=cap||n>=VE_TEXT)continue;
        int punct=vt_call_punct_key(event_key,n);
        /* Retain the physically tested meaningful short-line proof on DARK
         * FATE. Other weak candidates need an already qualified source. */
        int proof=!punct&&(!event_raw.weak||(call_short_proof&&event_raw.weak==VT_SHORT_DIALOGUE));
        if(!ve_single_observe_ex(&event_single,event_raw.caller,event_raw.ms,event_key,(unsigned)n,proof))continue;
        if(!event_raw.weak&&!punct&&ve_consensus(&event_consensus,event_raw.caller,event_raw.ms,event_key,(unsigned)n)){
            memcpy(out,event_key,n);out[n]=0;picked_n=n;
            ve_single_pair(&event_single,event_raw.ms);
        }
    }
    return picked_n?picked_n:ve_single_pick(&event_single,now,out,cap);
}
/* Non-event games: short candidates cannot discover or switch a caller.
 * Share the stream serial clock, so a late short match never replaces a
 * newer ordinary match. Process at most the eight admitted weak records. */
static size_t call_short_poll(char *out,size_t cap,VthCallMatch match,void *ctx,uint32_t now){
    size_t picked=0;
    for(unsigned i=0;i<VE_WEAK_MAX&&ve_take(&event_queue,&event_raw);i++){
        if(!ve_short_fresh(&event_raw,learning.selected,seen,now)||
           !vt_call_short_verified(&call_filters,event_raw.raw,event_raw.n))continue;
        size_t n=vt_call_filter_match(&call_filters,event_raw.raw,event_raw.n,VJO_HOOK_ENC_AUTO,event_key,sizeof(event_key),match,ctx);
        if(!n||n>=cap)continue;
        memcpy(out,event_key,n+1u);picked=n;seen=event_raw.seq;
    }
    return picked;
}
size_t vth_call_poll(char *out,size_t cap,VthCallMatch match,void *ctx){
    if(!out||cap<VTH_CAPTURE_CAP||!match||!vth_call_active()||
       !__atomic_load_n(&live,__ATOMIC_ACQUIRE))return 0;
    if(watch_enabled){
        watch_step();uint32_t ptr=__atomic_load_n(&watch_ptr,__ATOMIC_ACQUIRE);
        if(!vtw_take(&watch_sample,ptr))return 0;
        size_t n=vt_call_filter_match(&call_filters,watch_sample.raw,watch_sample.n,VJO_HOOK_ENC_CP932,out,cap,match,ctx);
        if(ptr!=__atomic_load_n(&watch_ptr,__ATOMIC_ACQUIRE))return 0;
        return n;
    }
    if(stride_mode){
        uint16_t words[VTSR_WORDS];unsigned used=0;
        int r=vtsr_take(&stride_latest,&stride_seen,words);
        if(!r)return 0;
        if(r<0||vtsr_parse(words,VTSR_WORDS,vt_stride_map,sizeof(vt_stride_map)/sizeof(vt_stride_map[0]),out,(unsigned)cap,&used)!=VTSR_OK)return VTH_CALL_REJECT;
        /* Known caller, not a discovery candidate. Let the existing
         * worker perform exact/normalized/layout lookup and miss handling. */
        return strlen(out);
    }
    if(call_events)return call_event_poll(out,cap,match,ctx);
    uint32_t now=(uint32_t)(sceKernelGetSystemTimeWide()/1000u);
    __atomic_store_n(&event_ms,now,__ATOMIC_RELAXED);
    VtCallCandidate candidates[CALL_SLOTS]={0};
    for(unsigned i=0;i<CALL_SLOTS;i++){
        VjoStreamSnap *s=&call_pending[i];
        if(!vjo_stream_read(&call_slots[i],i+1,call_base,s)||s->kind!=VT_CALL_KIND||
           !vt_call_new(&learning.slot[i],s->key,s->seq))continue;
        size_t n=call_match_snap(s,out,cap,match,ctx);
        if(!n)continue;
        uint32_t h=2166136261u;for(size_t j=0;j<n;j++)h=(h^(uint8_t)out[j])*16777619u;
        if(!h)h=1;
        if(!vt_call_punct_key(out,n))vt_call_prove(&learning.slot[i],h);
        else if(learning.selected!=s->key)continue;
        candidates[i]=(VtCallCandidate){s->key,s->seq,h,learning.slot[i].count>=VT_CALL_PROOF};
    }
    int picked=vt_call_pick(candidates,CALL_SLOTS,learning.selected,seen);
    if(picked<0)return call_short_poll(out,cap,match,ctx,now);
    VjoStreamSnap *s=&call_pending[picked];
    /* Keep at most one caller, without freezing discovery of the others. */
    if(learning.selected!=s->key){
        VjoStreamSlot *p=&call_slots[picked];
        if(vjo_stream_try_lock(p)){
            int same=p->key==call_base+s->key;
            if(same){
                vjo_stream_keep(p);
                for(unsigned i=0;i<CALL_SLOTS;i++)if(i!=(unsigned)picked)
                    __atomic_store_n(&call_slots[i].kept,0u,__ATOMIC_RELEASE);
                learning.selected=s->key;
                __atomic_store_n(&short_caller,s->key,__ATOMIC_RELEASE);
            }
            vjo_stream_unlock(p);
        }
    }
    size_t n=call_match_snap(s,out,cap,match,ctx);
    if(n)seen=s->seq;
    size_t short_n=call_short_poll(out,cap,match,ctx,now);
    return short_n?short_n:n;
}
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
    if(mono_mode){
        if(__atomic_load_n(&live,__ATOMIC_ACQUIRE)&&slot<nsites){
            uint32_t lr=frame[14]&~1u;
            if(slot==1&&(lr<=mono_capture.begin||lr>=mono_capture.end)){
                __atomic_sub_fetch(&callbacks,1,__ATOMIC_RELEASE);return cont;
            }
            uint32_t expect=0;int notify=0;
            if(__atomic_compare_exchange_n(&scratch_lock,&expect,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){
                if(__atomic_exchange_n(&mono_gap,0,__ATOMIC_ACQ_REL)){mono_capture.active=0;mono_capture.calls=0;mono_capture.candidate_n=0;}
                uint32_t owner=(uint32_t)sceKernelGetThreadId();
                if(slot==0){unsigned seq=mono_capture.seq;vmd_render(&mono_capture,owner);notify=seq!=mono_capture.seq;}
                else if(slot==1&&vmd_caller(&mono_capture,frame[14],owner)){
                    uint32_t p=frame[1],units=0;
                    if(!(p&3u)&&readable(p,12)==12){
                        memcpy(&units,(const void*)(uintptr_t)(p+8u),4);
                        if(units&&units<=VMD_UNITS&&p<=UINT32_MAX-12u&&readable(p+12u,units*2u)==units*2u)memcpy(mono_raw,(const void*)(uintptr_t)(p+12u),units*2u);
                        else units=0;
                    }
                    vmd_sprite(&mono_capture,mono_raw,units);
                }
                __atomic_store_n(&scratch_lock,0,__ATOMIC_RELEASE);
            }else __atomic_store_n(&mono_gap,1,__ATOMIC_RELEASE);
            if(notify)vth_native_notify();
        }
        __atomic_sub_fetch(&callbacks,1,__ATOMIC_RELEASE);return cont;
    }
    if(__atomic_load_n(&live,__ATOMIC_ACQUIRE)&&slot<nsites){uint32_t expect=0;int notify=0;
        if(__atomic_compare_exchange_n(&scratch_lock,&expect,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){
            unsigned enc=0;frame[15]=s->address;
            unsigned n=vt_site_capture(s->luna,s->ver,frame,read_game,0,scratch,sizeof(scratch),&enc);
            if(n&&s->haruka_color&&enc==VJO_HOOK_ENC_CP932&&vthc_has_open(scratch,n)){
                /* The first NUL can be a color terminator. Re-read only the
                 * same mapped block, bounded by the existing stream capacity. */
                unsigned got=read_game(0,frame[4],scratch,sizeof(scratch),VJO_HOOK_READ_SPAN);
                n=got<=sizeof(scratch)?vthc_parse(scratch,got):0;
            }
            if(fragment_mode&&s->haruka_color){
                if(n)vtf_offer(&fragment_queue,sceKernelGetSystemTimeWide(),scratch,n,enc);
                else vtf_gap(&fragment_queue);
                notify=1;
            }else if(n)notify=vjo_stream_offer(&slots[slot],&clock,scratch,n,enc)>0;
            __atomic_store_n(&scratch_lock,0,__ATOMIC_RELEASE);
        }else if(fragment_mode&&s->haruka_color){vtf_gap(&fragment_queue);notify=1;}
        if(notify)vth_native_notify();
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
    if(n>0){custom=1;if(!vt_custom_valid(profile.raw,(unsigned)n,title))return -1;}
    else {if(n!=VTB_NO_SELECTION)return -1;const VtHookEntry *e=vt_hook_find(title);if(!e||(!e->ported&&!e->verified)){profile.nl=profile.nv=0;vjo_hook_profile_clear();return 0;}
        n=vtb_client_profile(0,profile.raw,sizeof(profile.raw));if(n<=0||!digest_equal(profile.raw,(unsigned)n,e->sha256))return -1;}
    return vjo_hook_profile_parse(&profile,title,(unsigned)n)?1:-1;
}
static int range(uint32_t base,uint32_t size,uint32_t off){return off<size&&size-off>=16&&base<=UINT32_MAX-off&&readable(base+off,16)==16;}
/* Diagnostic-only return: D1vvvvss, where vvvv is the observed APP_VER
 * and ss is the furthest rejected stage. Never bypass a placement check. */
static void diag_stage(unsigned *stage,unsigned value){if(value>*stage)*stage=value;}
static int diag_code(uint16_t version,unsigned stage){return (int)(0xd1000000u|((uint32_t)version<<8)|stage);}
static int install(SceUID mod,uint32_t base,uint32_t size,uint32_t off,int thumb,const VjoLunaSite *l,const VjoPlaceVerified *v,const uint8_t *snapshot){
    if(nsites>=SITES||!range(base,size,off)||memcmp(snapshot,(const void*)(uintptr_t)(base+off),16))return 0;
    for(unsigned i=0;i<nsites;i++){uint32_t a=sites[i].address,b=base+off;if(a>=b?a-b<16:b-a<16)return 0;}
    unsigned i=nsites;Site *s=&sites[i];s->luna=l;s->ver=v;s->address=base+off;s->haruka_color=0;
    slots[i].kind=VJO_STREAM_KIND_SITE;slots[i].key=off+1;slots[i].site=l;
    s->uid=taiHookFunctionOffset(&s->ref,mod,0,off,thumb,(const void*)observers[i]);
    if(s->uid<0){slots[i].key=0;return 0;}nsites++;return 1;
}
/* Only the verified PCSG00708 AOT build is accepted. A pin miss leaves the
 * ordinary profile engine available; a failed partial install is not retried. */
static int mono_open(void){
    SceKernelModuleInfo m={0};tai_module_info_t t={0};
    int found=0;
    for(unsigned attempt=0;attempt<12;attempt++){
        m.size=sizeof(m);t.size=sizeof(t);
        if(taiGetModuleInfo("MonoAssembliesPSP2",&t)>=0&&sceKernelGetModuleInfo(t.modid,&m)>=0){found=1;break;}
        sceKernelDelayThread(150000);
    }
    if(!found||t.module_nid!=0xF256AE22u||strcmp(m.module_name,"MonoAssembliesPSP2")||m.segments[0].memsz!=0x019CA494u||m.segments[1].memsz!=0x00384DE0u||!(m.segments[0].perms&1u))return VTH_SITE_PIN;
    VmaRegion r[2]={{0}};
    for(unsigned i=0;i<2;i++){
        uint32_t b=(uint32_t)(uintptr_t)m.segments[i].vaddr,n=m.segments[i].memsz;
        if(!b||b>UINT32_MAX-n||readable(b,n)!=n)return VTH_SITE_PIN;
        r[i]=(VmaRegion){b,n,(const uint8_t*)(uintptr_t)b};
    }
    vma_scan(r,&mono_aot);
    if(mono_aot.matches!=1||mono_aot.matched_build!=101||mono_aot.version!=67||mono_aot.off[0]!=0x0042381cu||mono_aot.off[1]!=0x000f2468u||mono_aot.off[2]!=0x00422400u)return VTH_SITE_PIN;
    uint32_t base=r[0].base,size=r[0].n,render=mono_aot.off[2],end=vma_method_end(r,&mono_aot,render);
    if(!end||end-render<20u)return VTH_SITE_PIN;
    uint32_t off[2]={render,mono_aot.off[1]};uint8_t sig[2][16];
    for(unsigned i=0;i<2;i++){
        if(!range(base,size,off[i]))return VTH_SITE_PIN;
        if(vma_word(r[0].p+off[i])==0xe1a0c00du)off[i]+=4u;
        if(!range(base,size,off[i])||vjo_place_check(r[0].p,size,base,off[i],0)!=VJO_PLACE_OK)return VTH_SITE_PIN;
        memcpy(sig[i],r[0].p+off[i],16);
    }
    memset(&mono_capture,0,sizeof(mono_capture));mono_capture.begin=base+render;mono_capture.end=base+end;
    opened=1;nsites=0;seen=0;mono_mode=1;mono_gap=0;fragment_mode=0;
    for(unsigned i=0;i<SITES;i++)sites[i].uid=-1;
    for(unsigned i=0;i<2;i++){
        if(!install(t.modid,base,size,off[i],0,0,0,sig[i])){vth_site_close();return VTH_SITE_INSTALL;}
    }
    __atomic_store_n(&live,1,__ATOMIC_RELEASE);return VTH_SITE_ACTIVE;
}
int vth_site_open(const char *title){
    if(opened)return VTH_SITE_BUSY;
    if(!vt_profile_title(title)||!VJO_IMPORT_READY(sceAppMgrAppParamGetString)||!VJO_IMPORT_READY(sceKernelGetMemBlockInfoByAddr)||!VJO_IMPORT_READY(taiGetModuleInfo)||!VJO_IMPORT_READY(sceKernelGetModuleInfo)||!VJO_IMPORT_READY(taiHookFunctionOffsetForUser))return VTH_SITE_UNSUPPORTED;
    char actual[16]={0};if(sceAppMgrAppParamGetString(sceKernelGetProcessId(),12,actual,sizeof(actual))<0||strcmp(actual,title))return VTH_SITE_UNSUPPORTED;
    SceKernelModuleInfo m={0};m.size=sizeof(m);tai_module_info_t t={0};t.size=sizeof(t);
    if(taiGetModuleInfo(TAI_MAIN_MODULE,&t)<0)return diag_code(0,1);
    if(sceKernelGetModuleInfo(t.modid,&m)<0||!m.segments[0].vaddr||!m.segments[0].memsz)return diag_code(0,2);
    size_t len=sceClibStrnlen(m.path,sizeof(m.path));if(len<10||len==sizeof(m.path)||strcmp(m.path+len-9,"eboot.bin")||(m.path[len-10]!='/'&&m.path[len-10]!=':'))return diag_code(0,3);
    uint16_t appv=loaded_version(m.path,title);
    call_events=ve_verified_build(title,appv,t.module_nid);
    call_short_proof=!strcmp(title,"PCSG00530")&&appv==0x0100u&&t.module_nid==0x846F514Cu;
    /* A missing profile can use CALL, but a selected malformed custom
     * profile or a broker/archive error must not silently bypass validation. */
    int loaded=load_profile(title);
    if(loaded<0){vjo_hook_profile_clear();return VTH_SITE_UNSUPPORTED;}
    if(!custom&&!strcmp(title,"PCSG00708")){
        int rc=mono_open();
        if(rc!=VTH_SITE_PIN)return rc;
    }
    call_filters=vt_call_filters(loaded>0&&!custom?&profile:0);
    voice_mode=0;stride_mode=0;stride_seen=0;memset(&stride_latest,0,sizeof(stride_latest));
    watch_enabled=0;watch_ptr=0;watch_next=0;memset(&watch_sample,0,sizeof(watch_sample));memset(watch_ranges,0,sizeof(watch_ranges));
    unsigned stage=4;
    opened=1;nsites=0;seen=0;sc3_count=0;memset(slots,0,sizeof(slots));memset(&clock,0,sizeof(clock));for(unsigned i=0;i<SITES;i++)sites[i].uid=-1;
    const VjoSc3Pin *pin=vjo_sc3_pin(title);
    if(!custom&&pin&&pin->bytes<=sizeof(sc3)&&!vtb_client_sc3(sc3,pin->bytes)&&digest_equal(sc3,pin->bytes,pin->sha256))sc3_count=(pin->bytes-VJO_SC3_HEADER)/2;
    uint32_t base=(uint32_t)(uintptr_t)m.segments[0].vaddr,size=m.segments[0].memsz;const uint8_t *code=(const uint8_t*)(uintptr_t)base;
    for(unsigned i=0;i<profile.nv;i++){
        const VjoPlaceVerified *v=&profile.verified[i];uint32_t off=v->off;
        if(!vjo_place_verified_version(v,appv)||(custom&&(!appv||appv!=v->app_ver))){diag_stage(&stage,appv?6:5);continue;}
        if(!range(base,size,off)){diag_stage(&stage,7);continue;}
        if(v->encoding==VJO_HOOK_ENC_SC3&&!sc3_count){diag_stage(&stage,8);continue;}
        uint8_t sig[16];memcpy(sig,code+off,16);
        int check=vjo_place_check_verified(v,code,size,base,t.module_nid);
        if(check!=VJO_PLACE_OK){diag_stage(&stage,0x20u+(unsigned)check);continue;}
        if(custom){check=vjo_place_check(code,size,base,off,v->thumb);if(check!=VJO_PLACE_OK){diag_stage(&stage,0x40u+(unsigned)check);continue;}}
        const VjoLunaSite *same=vjo_luna_site_at(profile.luna,profile.nl,off,appv,base,size);
        if(!install(t.modid,base,size,off,v->thumb,same,v,sig))diag_stage(&stage,0x60);
    }
    for(unsigned i=0;i<profile.nl;i++){
        const VjoLunaSite *l=&profile.luna[i];uint32_t off=vjo_luna_offset(l,base,size);
        if(!appv){diag_stage(&stage,5);continue;}
        if(!vjo_luna_ported(l)||!vjo_luna_version_ok(profile.luna,profile.nl,l,appv)){diag_stage(&stage,6);continue;}
        if(off==VJO_LUNA_NO_OFFSET||!range(base,size,off)){diag_stage(&stage,7);continue;}
        uint8_t sig[16];memcpy(sig,code+off,16);int thumb=vjo_place_isa(sig,16,l->addr);
        if(thumb<0){diag_stage(&stage,0x10);continue;}
        int check=vjo_place_check(code,size,base,off,thumb);
        if(check!=VJO_PLACE_OK){diag_stage(&stage,0x40u+(unsigned)check);continue;}
        if(!install(t.modid,base,size,off,thumb,l,0,sig))diag_stage(&stage,0x60);
        else if(!custom&&vthc_identity(title,appv,t.module_nid,off)&&l->reg==4u&&l->padding==0&&l->func==VJO_LUNA_NONE&&l->flags==VJO_LUNA_F_FULL_STRING&&l->encoding==VJO_HOOK_ENC_CP932)sites[nsites-1u].haruka_color=1;
    }
    if(!nsites){
        /* Preserve explicit custom-rule failures; automatic CALL fallback
         * is for built-in or missing rules, after native site checks. */
        stride_mode=!custom&&vtsr_identity(title,appv,t.module_nid)&&VTSR_CALLER<size;
        voice_mode=!custom&&vtv_identity(title,appv,t.module_nid)&&VTV_CALLER<size;
        if(!custom&&appv&&call_open(t.name,base,size)){
            watch_enabled=vt510_identity(title,appv,t.module_nid,size);
            if(watch_enabled){
                for(unsigned j=0;j<4u;j++)if((m.segments[j].perms&7u)==6u)
                    watch_ranges[j]=(VtwRange){(uint32_t)(uintptr_t)m.segments[j].vaddr,m.segments[j].memsz};
                if(readable(base+VT510_CONTEXT,20)==20){
                    uint32_t ptr=vtw_bootstrap(code+VT510_CONTEXT,20,watch_ranges,4,VJO_STREAM_RAW);
                    if(ptr&&readable(ptr,VJO_STREAM_RAW)==VJO_STREAM_RAW)watch_ptr=ptr;
                }
            }
            __atomic_store_n(&call_mode,1,__ATOMIC_RELEASE);
            __atomic_store_n(&live,1,__ATOMIC_RELEASE);return VTH_SITE_ACTIVE;
        }
        opened=0;vjo_hook_profile_clear();return diag_code(appv,stage);
    }
    fragment_mode=nsites==1&&sites[0].haruka_color;
    if(fragment_mode)memset(&fragment_queue,0,sizeof(fragment_queue));
    __atomic_store_n(&live,1,__ATOMIC_RELEASE);return VTH_SITE_ACTIVE;
}
int vth_fragment_active(void){return __atomic_load_n(&live,__ATOMIC_ACQUIRE)&&fragment_mode;}
int vth_fragment_poll(char *out,size_t cap,size_t *len,uint64_t *us){
    if(!out||cap<VTH_CAPTURE_CAP||!len||!us||!vth_fragment_active())return 0;
    VtfEvent e;int rc=vtf_take(&fragment_queue,&e);if(rc!=1)return rc;
    const Site *s=&sites[0];
    size_t n=vjo_luna_text(s->luna,e.raw,e.n,e.enc,out,cap);
    n=n?vjo_hook_clean(out,n):0;
    if(!n)return -1;
    *len=n;*us=e.us;return 1;
}
size_t vth_site_poll(char *out,size_t cap){
    if(!out||cap<VTH_CAPTURE_CAP||!__atomic_load_n(&live,__ATOMIC_ACQUIRE))return 0;
    if(vth_call_active())return 0;
    if(mono_mode){
        uint32_t expect=0;size_t n=0;
        if(__atomic_compare_exchange_n(&scratch_lock,&expect,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)){
            n=vmd_poll(&mono_capture,out,cap);
            __atomic_store_n(&scratch_lock,0,__ATOMIC_RELEASE);
        }
        return n;
    }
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
    if(__atomic_load_n(&call_mode,__ATOMIC_ACQUIRE)){
        for(unsigned i=C_IMPORTS;i-->0;)if(call_uid[i]>=0){if(taiHookRelease(call_uid[i],call_ref[i])<0)return VTH_SITE_BUSY;call_uid[i]=-1;}
    }
    for(unsigned i=0;i<nsites;i++)if(sites[i].uid>=0){if(taiHookRelease(sites[i].uid,sites[i].ref)<0)return VTH_SITE_BUSY;sites[i].uid=-1;}
    sceKernelDelayThread(2000);if(__atomic_load_n(&callbacks,__ATOMIC_ACQUIRE))return VTH_SITE_BUSY;
    __atomic_store_n(&call_mode,0,__ATOMIC_RELEASE);fragment_mode=0;nsites=0;opened=0;mono_mode=0;watch_enabled=0;watch_ptr=0;vjo_hook_profile_clear();return VTH_SITE_OFF;
}
