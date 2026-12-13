/* Experimental, game-only USER plugin. No OCR, kernel or Shell hooks.
 * Inspired by Rubi's in-game capture design; independently implemented.
 * Manual capture only: in-game touch UI, plus the existing remote test command.
 * No game button combinations, no periodic image capture.
 * Prototype: uses the game's currently displayed framebuffer; a game may change buffers
 * concurrently. The address/range checks reduce risk but do not pin a game allocation.
 */
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/error.h>
#include <psp2/kernel/clib.h>
#include <psp2/net/net.h>
#include <psp2/sysmodule.h>
#include <psp2/touch.h>
#include <psp2/appmgr.h>
#include <taihen.h>
#include <stdint.h>
#include "capture_protocol.h"
#ifndef PSV_DESKTOP
#include "private_config.h"
#endif
#include "panel_protocol.h"
#include "layout.h"
#include "prefs.h"
#include "render_guard.h"
#include "render_ui_snapshot.h"
#include "render_ui_publish.h"
#include "menu_cache.h"
#include "hybrid_state.h"
#include "ui_labels.h"
#ifdef VTH_OFFLINE_TRIAL
#include "hybrid_button.h"
#include "hybrid_hook.h"
#include "hybrid_local.h"
#include "hybrid_font.h"
#include "hybrid_skip.h"
#ifdef VTH_GENERIC_HOOKS
#include "../offline-db/broker_core.h"
#include "fragment_assembly.h"
#include "fragment_queue.h"
#ifdef VTH_POLICY
#include "../offline-db/broker_client.h"
#ifdef VTH_PERSIST
#include "hybrid_startup.h"
#include "../offline-db/prefs_record.h"
#endif
#endif
#endif
#endif
#include "ocr_bridge.h"
#ifdef PSV_REMOTE
#include <psp2/kernel/rng.h>
#include <bearssl.h>
#ifdef PSV_DESKTOP
#include "network_config.h"
static VtcNetworkConfig network;
/* Export substitutes this one reserved slot in our own generic user plugin.
 * No Groq key or manager-admin capability is embedded. Volatile prevents
 * compiler folding of the placeholder bytes. */
static const volatile VtcNetworkConfig embedded_network = {
    .magic={'V','T','Z','0'},.host="VITATRANSLATE_PAIRING_SLOT_2026_V1"
};
static int network_ready;
static int prepare_network(void){
    const volatile unsigned char *src=(const volatile unsigned char*)&embedded_network;
    unsigned char *dst=(unsigned char*)&network;
    for(unsigned i=0;i<sizeof(network);i++)dst[i]=src[i];
    if(vtc_network_valid(&network)==0)return 0;
#ifdef VTH_PERSIST
    return vtc_network_load("ux0:data/vitatranslate-network.v11.bin",&network);
#else
    return vtc_network_load("ux0:data/vitatranslate-network.bin",&network);
#endif
}
#define VTC_TOKEN network.token
#define REMOTE_HOST network.host
#define REMOTE_PORT (((unsigned)network.port[0]<<8)|network.port[1])
#define VTC_PORT REMOTE_PORT
#define remote_point network.point
#else
#include "remote_config.h"
#endif
#define VTC_TIMEOUT 24000000u
#else
#define VTC_TIMEOUT 5000000u
#endif

/* Compiler-generated zeroing without using or initializing the game's libc heap. */
void *memset(void *dst,int value,size_t n) {
    volatile uint8_t *p=(volatile uint8_t*)dst;
    while(n--)*p++=(uint8_t)value;
    return dst;
}
#ifdef PSV_REMOTE
/* Freestanding routines required by BearSSL. No libc or game heap. */
void *memcpy(void *dst,const void *src,size_t n){
    uint8_t *d=dst;const uint8_t *s=src;
    for(size_t i=0;i<n;i++)d[i]=s[i];
    return dst;
}
void *memmove(void *dst,const void *src,size_t n){
    uint8_t *d=dst;const uint8_t *s=src;
    if((uintptr_t)d<=(uintptr_t)s){for(size_t i=0;i<n;i++)d[i]=s[i];}
    else while(n){n--;d[n]=s[n];}
    return dst;
}
int memcmp(const void *a,const void *b,size_t n){
    const uint8_t *x=a,*y=b;
    for(size_t i=0;i<n;i++)if(x[i]!=y[i])return (int)x[i]-(int)y[i];
    return 0;
}
size_t strlen(const char *s){size_t n=0;while(s[n])n++;return n;}
#endif

static volatile int running;
static SceUID worker=-1, net_pool=-1;
static int owned_net;
static uint32_t stage;
#ifdef VTH_OFFLINE_TRIAL
static SceUID hook_worker=-1;
static unsigned hook_started;
static unsigned hook_available,hook_has_line,hook_mode=VTH_AUTO,hook_request,hook_notice;
#ifdef VTH_PERSIST
static uint32_t policy_generation;
static unsigned startup_mode=VTH_AUTO,startup_fuzzy;
static unsigned hook_fuzzy;
static int startup_policy_rc;
static unsigned prefs_status; /* 0 pending/default, 1 saved, 2 error */
#endif
enum { HD_NONE,HD_MEMORY,HD_CORE,HD_PACK,HD_DB,HD_SITE,HD_QUERY,HD_LOCK };
static unsigned hook_failure;
static uint32_t hook_detail;
static void hook_diagnose(unsigned reason,int detail){
    __atomic_store_n(&hook_detail,(uint32_t)detail,__ATOMIC_RELEASE);
    __atomic_store_n(&hook_failure,reason,__ATOMIC_RELEASE);
}
/* Local-only trial. 0 waiting, 1 ready, 2 miss, 3 unavailable. */
static VtoGameLookup local_db;
static uint8_t local_staging[VTC_PANEL_PAGES*PREF_PAGE_BYTES];
static char local_line[VTH_CAPTURE_CAP],local_latest[VTH_CAPTURE_CAP];
static char local_text[VTO_SERVICE_TEXT];
static size_t local_line_len,local_text_len;
static uint32_t local_line_id,local_shown_id;
static VthSkipGate local_skip;
#ifdef VTH_GENERIC_HOOKS
static VtfAssembly local_fragments;
static SceUID hook_wake_event=-1;
static uint32_t native_epoch;
static void hook_wake(void){SceUID id=__atomic_load_n(&hook_wake_event,__ATOMIC_ACQUIRE);if(id>=0)sceKernelSetEventFlag(id,1);}
void vth_native_notify(void){__atomic_add_fetch(&native_epoch,1u,__ATOMIC_RELEASE);hook_wake();}
static int local_query_cancel(void *ctx){return !running||__atomic_load_n(&native_epoch,__ATOMIC_ACQUIRE)!=*(const uint32_t*)ctx;}
#endif
#endif
static int32_t stage_rc;
static uint32_t last_job;
/* Game-budget only: 4 packed pages (62,208 B) plus one staging buffer. */
static uint8_t panel[VTC_PANEL_PAGES*PREF_PAGE_BYTES];
static uint8_t incoming[VTC_PANEL_PAGES*PREF_PAGE_BYTES];
static unsigned pages,page;
static unsigned rendered_w,rendered_h;
/* AI status is independent of the shared subtitle. All hybrid metadata
 * and bitmap bytes are protected by panel_lock. Lock order: touch -> panel;
 * never hold either lock over network, SQLite or rendering preparation. */
static VthState hybrid;
static unsigned panel_visible_cache;
static volatile int ui_state; /* AI only: 0 idle, 1 working, 3 error, 4 clean capture */
static volatile int touch_request,cancel_request,drawn,ui_enabled;
static volatile uint32_t clean_frames;
static SceKernelLwMutexWork panel_lock,touch_lock;
static int locks_ready;
static tai_hook_ref_t display_ref,peek_ref,read_ref;
static SceUID display_hook=-1,peek_hook=-1,read_hook=-1;
static uint8_t owner[256],active[256];
static uint64_t touch_stamp;
static int touch_initialized;
static VtcLayout layout={880,16,0,0,0,0},draft;
/* Saved rectangle is never cleared by the full-screen toggle. VTS3 retains
 * the rectangle per title; the active mode is session-local in this build. */
static int use_region;
static VtcPrefs prefs=PREF_DEFAULT,prefs_origin;
static volatile int menu;
/* Protected by touch_lock; 64-bit deadline must not be read unlocked on ARM. */
static uint64_t reflow_deadline;
static unsigned render_busy;
static VtcFrameGate frame_gate;
static VtcUiSnapshot render_ui_cache;
static VtcUiPublication render_ui_publication;
static uint32_t render_ui_epoch;
/* Owned RAM only, allocated by worker before the display hook is installed.
 * A single serialized renderer owns the cache; no asynchronous writers. */
static SceUID menu_cache_block=-1;
static SceDisplayFrameBuf menu_canvas;
static VtmcCache menu_cache;
static int free_user(void);
static void menu_cache_init(void){
    unsigned bytes=vtc_page_round(VTMC_BYTES);
    /* Leave the existing reserve plus 2 MiB for lookup/worker allocations. */
    if(!vtc_fits(free_user(),bytes+2u*1024u*1024u))return;
    menu_cache_block=sceKernelAllocMemBlock("vtMenuCache",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,bytes,0);
    if(menu_cache_block<0)return;
    void *p=0;if(sceKernelGetMemBlockBase(menu_cache_block,&p)<0||!p){sceKernelFreeMemBlock(menu_cache_block);menu_cache_block=-1;return;}
    menu_canvas=(SceDisplayFrameBuf){.size=sizeof(menu_canvas),.base=p,.pitch=VTMC_W,.width=VTMC_W,.height=VTMC_MAX_H,.pixelformat=0};
}
/* Call while holding touch_lock before changing geometry/interaction state. */
static void render_ui_change(void){__atomic_add_fetch(&render_ui_epoch,1u,__ATOMIC_RELEASE);}
static uint64_t outline_stamp;
static VtcPrefs outline_prefs;
static int outline_active;
static volatile int selecting;
static volatile unsigned settings_revision,settings_saved;
static char title_id[12];
static int gesture=-1,gesture_x,gesture_y,gesture_last_x,gesture_last_y,dragging;
static unsigned gesture_kind;
static uint64_t gesture_start;
static VtcLayout gesture_origin;

/* Called with touch_lock held, or before installing the display/touch hooks.
 * Readers see only a fully committed geometry/interaction snapshot. The
 * mutable touch state and panel pixels are never accessed through the slots. */
static void render_ui_publish(void){
    VtcUiSnapshot s={.layout=layout,.draft=draft,.prefs=prefs,
        .selecting=selecting,.dragging=dragging,.menu=menu,.region=use_region,
        .adjusting=gesture>=0&&(gesture_kind==6||gesture_kind==7),.gesture_active=gesture>=0,
        .epoch=__atomic_load_n(&render_ui_epoch,__ATOMIC_ACQUIRE),.valid=1};
    if(!layout_valid(s.layout)||!prefs_valid(s.prefs))s.valid=0;
    /* Producer owns the current index; the published slot is immutable
       until the next publish. Avoid publication on unchanged touch polls. */
    unsigned current=__atomic_load_n(&render_ui_publication.state,__ATOMIC_ACQUIRE)&3u;
    const VtcUiSnapshot *old=&render_ui_publication.slot[current];
    if(old->valid&&old->epoch==s.epoch&&
       !memcmp(&old->layout,&s.layout,sizeof(s.layout))&&
       !memcmp(&old->draft,&s.draft,sizeof(s.draft))&&
       !memcmp(&old->prefs,&s.prefs,sizeof(s.prefs))&&
       old->selecting==s.selecting&&old->dragging==s.dragging&&old->menu==s.menu&&
       old->region==s.region&&old->adjusting==s.adjusting&&old->gesture_active==s.gesture_active)return;
    vt_ui_publish(&render_ui_publication,&s);
}

static int subtitle_visible(void){return __atomic_load_n(&panel_visible_cache,__ATOMIC_ACQUIRE)!=0;}
/* All callers hold panel_lock. Touch hit tests use a snapshot without
 * waiting for framebuffer painting on every touch sample. */
static void subtitle_update(void){__atomic_store_n(&panel_visible_cache,(unsigned)vth_visible(&hybrid),__ATOMIC_RELEASE);}
static void subtitle_hide(void){if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){vth_hide(&hybrid);subtitle_update();sceKernelUnlockLwMutex(&panel_lock,1);}}
static void panel_metadata(VthBitmap b){pages=b.pages;page=0;rendered_w=b.w;rendered_h=b.h;subtitle_update();}

/* Callers hold touch_lock. Capture worker and display use coherent snapshots. */
static void request_reflow(void){reflow_deadline=(uint64_t)sceKernelGetSystemTimeWide()+VTC_REFLOW_DELAY_US;
#if defined(VTH_OFFLINE_TRIAL) && defined(VTH_GENERIC_HOOKS)
    hook_wake();
#endif
}
static void clear_reflow(void){reflow_deadline=0;}
static int take_reflow(VthSource source){
    int due=0;
    if(sceKernelLockLwMutex(&touch_lock,1,0)>=0){
        if(ui_enabled&&subtitle_visible()&&vtc_reflow_due((uint64_t)sceKernelGetSystemTimeWide(),reflow_deadline,gesture>=0,menu)){
            if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){if(hybrid.shown.source==source){clear_reflow();due=1;}sceKernelUnlockLwMutex(&panel_lock,1);}
        }
        sceKernelUnlockLwMutex(&touch_lock,1);
    }
    return due;
}
static void gesture_begin(unsigned id,unsigned kind,int x,int y,uint64_t stamp){
    if(gesture>=0)return;
    render_ui_change();
    gesture=(int)id;gesture_kind=kind;gesture_x=gesture_last_x=x;gesture_y=gesture_last_y=y;
    gesture_start=stamp;gesture_origin=layout;prefs_origin=prefs;dragging=0;draft=layout;
}
static void gesture_move(unsigned id,int x,int y,uint64_t stamp){
    if(gesture!=(int)id)return;
    gesture_last_x=x;gesture_last_y=y;
    if(gesture_kind==2 && ui_state!=1 && ui_state!=4 && !selecting){
        if(stamp-gesture_start>=VTC_HOLD_US)dragging=1;
        if(dragging)layout=layout_move(gesture_origin,(int)gesture_origin.bx+x-gesture_x,(int)gesture_origin.by+y-gesture_y);
    }
    if(gesture_kind==5 && selecting)draft=layout_box(layout,gesture_x,gesture_y,x,y);
    if(gesture_kind==6 && subtitle_visible()) prefs=prefs_move(prefs_origin,(int)prefs_origin.px+x-gesture_x,(int)prefs_origin.py+y-gesture_y);
    if(gesture_kind==7 && subtitle_visible()) prefs=prefs_resize(prefs_origin,(int)prefs_origin.pw+x-gesture_x,(int)prefs_origin.ph+y-gesture_y);
}

static void touch_action(unsigned who){
    if(who==2){
        if(ui_state==1 || ui_state==4){if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){cancel_request=1;vth_cancel(&hybrid,hybrid.pending[VTH_AI]);subtitle_update();sceKernelUnlockLwMutex(&panel_lock,1);}}
        else if(ui_state==0 || ui_state==3){touch_request=1;}
    }else if(who==8){
        subtitle_hide();clear_reflow();
    }else if(who==3){
        if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
            if(vth_visible(&hybrid)&&pages)page=(page+1)%pages;
            sceKernelUnlockLwMutex(&panel_lock,1);
        }
    }
}
/* The modal is fixed and uses explicit, generously sized touch targets. */
#ifdef VTH_PERSIST
#define VT_MENU_SHIFT 52
#else
#define VT_MENU_SHIFT 0
#endif
static void menu_action(int x,int y){
    if(vtc_inside(x,y,690,36,86,44)){menu=0;
#if defined(VTH_OFFLINE_TRIAL) && defined(VTH_GENERIC_HOOKS)
        hook_wake();
#endif
        return;}
#ifdef VTH_OFFLINE_TRIAL
#ifdef VTH_PERSIST
    unsigned fuzzy_action=vth_fuzzy_action(menu,x,y);
    if(fuzzy_action){
        if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
            if(!startup_policy_rc&&__atomic_load_n(&hook_available,__ATOMIC_ACQUIRE)){
                unsigned old=__atomic_load_n(&hook_fuzzy,__ATOMIC_ACQUIRE),next=vto_fuzzy_step(old,fuzzy_action==VTH_MENU_FUZZY_MINUS?-1:1);
                if(next!=old){
                    __atomic_store_n(&hook_fuzzy,next,__ATOMIC_RELEASE);settings_revision++;
                    /* Cancel any old-threshold result; the Hook worker owns
                     * SQLite and will retry the current dialogue itself. */
                    vth_cancel(&hybrid,hybrid.pending[VTH_HOOK]);
                    if(hybrid.dialogue&&(hybrid.mode==VTH_AUTO||hybrid.mode==VTH_MANUAL))__atomic_store_n(&hook_request,1,__ATOMIC_RELEASE);
#ifdef VTH_GENERIC_HOOKS
                    vth_native_notify();
#endif
                }
            }
            sceKernelUnlockLwMutex(&panel_lock,1);
        }
#ifdef VTH_GENERIC_HOOKS
        hook_wake();
#endif
        return;
    }
#endif
    unsigned action=vth_menu_action(menu,x,y);
    if(action==VTH_MENU_AUTO||action==VTH_MENU_QUERY){
        if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
            if(__atomic_load_n(&hook_available,__ATOMIC_ACQUIRE)&&hybrid.pack_ready&&hybrid.compatible){
                if(action==VTH_MENU_QUERY){if(hybrid.dialogue&&(hybrid.mode==VTH_AUTO||hybrid.mode==VTH_MANUAL)){__atomic_store_n(&hook_request,1,__ATOMIC_RELEASE);menu=0;}}
                else {VthMode mode=hybrid.mode==VTH_AUTO?VTH_MANUAL:VTH_AUTO;vth_configure(&hybrid,mode,1,1,hybrid.pack_generation);__atomic_store_n(&hook_mode,mode,__ATOMIC_RELEASE);__atomic_store_n(&hook_request,0,__ATOMIC_RELEASE);subtitle_update();
#ifdef VTH_PERSIST
                    settings_revision++;
#endif
                }
            }
            sceKernelUnlockLwMutex(&panel_lock,1);
        }
#ifdef VTH_GENERIC_HOOKS
        hook_wake();
#endif
        return;
    }
#endif
    if(vtc_inside(x,y,218,92,170,44)){
        if(layout_has_region(layout)){use_region=1;settings_revision++;}
        else {menu=0;selecting=1;draft=layout;subtitle_hide();}
        return;
    }
    if(vtc_inside(x,y,398,92,170,44)){use_region=0;settings_revision++;return;}
    if(vtc_inside(x,y,578,92,172,44)){menu=0;selecting=1;draft=layout;subtitle_hide();return;}
    for(unsigned i=0;i<4;i++)if(vtc_inside(x,y,402+i*88,200+VT_MENU_SHIFT,82,44)){
        prefs.effort=i;settings_revision++;return;
    }
    if(vtc_inside(x,y,548,254+VT_MENU_SHIFT,90,48)&&prefs.font>16){prefs.font-=2;request_reflow();settings_revision++;return;}
    if(vtc_inside(x,y,666,254+VT_MENU_SHIFT,84,48)&&prefs.font<36){prefs.font+=2;request_reflow();settings_revision++;return;}
    if(vtc_inside(x,y,548,310+VT_MENU_SHIFT,202,44)){prefs.light=!prefs.light;settings_revision++;return;}
    if(vtc_inside(x,y,218,364+VT_MENU_SHIFT,532,44)){VtcPrefs p=PREF_DEFAULT;p.input=prefs.input;p.effort=prefs.effort;prefs=p;request_reflow();settings_revision++;}
}
static void gesture_end(unsigned id,uint64_t stamp){
    if(gesture!=(int)id)return;
    uint64_t held=stamp-gesture_start;
    int dx=gesture_last_x-gesture_x,dy=gesture_last_y-gesture_y;
    int moved=dx>12||dx<-12||dy>12||dy<-12;
    if(gesture_kind==2){
        if(dragging){settings_revision++;}
        else if(!moved&&held<VTC_HOLD_US){
            if(selecting)selecting=0;
            else touch_action(2);
        }
    }else if(gesture_kind==4 && ui_state!=1 && ui_state!=4){
        if(!moved&&selecting)selecting=0;
        else if(!moved)menu=!menu;
    }else if(gesture_kind==5 && selecting){
        VtcLayout box=layout_box(layout,gesture_x,gesture_y,gesture_last_x,gesture_last_y);
        if(box.w>=16&&box.h>=16&&layout_valid(box)){layout=box;use_region=1;settings_revision++;selecting=0;}
    }else if(gesture_kind==3 && !moved)touch_action(3);
    else if(gesture_kind==8 && !moved &&
        vtc_inside(gesture_last_x,gesture_last_y,prefs.px+prefs.pw-PREF_CLOSE_W,prefs.py,PREF_CLOSE_W,PREF_CLOSE_H))touch_action(8);
    else if(gesture_kind==6 && (prefs.px!=prefs_origin.px||prefs.py!=prefs_origin.py))settings_revision++;
    else if(gesture_kind==7 && (prefs.pw!=prefs_origin.pw||prefs.ph!=prefs_origin.ph)){settings_revision++;request_reflow();}
    else if(gesture_kind==9 && !moved)menu_action(gesture_x,gesture_y);
    gesture=-1;dragging=0;render_ui_change();
}
static void filter_touch(SceUInt32 port,SceTouchData *data,int n,SceUInt32 capacity){
    if(port!=SCE_TOUCH_PORT_FRONT || !data || n<=0 || (unsigned)n>capacity || n>64 || !locks_ready || !ui_enabled)return;
    if(sceKernelLockLwMutex(&touch_lock,1,0)<0)return;
    /* Process each returned history sample in chronological order. Retain
       consumed ID ownership after release to filter duplicate history reads. */
    uint64_t done=0;
    for(int k=0;k<n;k++){
        int best=-1;
        for(int i=0;i<n;i++)if(!(done&(UINT64_C(1)<<i))&&(best<0||data[i].timeStamp<data[best].timeStamp))best=i;
        if(best<0)break;
        done|=UINT64_C(1)<<best;
        SceTouchData *d=&data[best];
        unsigned count=d->reportNum;
        if(count>SCE_TOUCH_MAX_REPORT)continue;
        if(!touch_initialized || d->timeStamp>touch_stamp){
            uint8_t seen[256]={0};
            for(unsigned i=0;i<count;i++){
                SceTouchReport *r=&d->report[i];unsigned id=r->id;
                seen[id]=1;
                if(!active[id]){
                    /* Vita front panel reports 1920 x 1088 touch coordinates. */
                    owner[id]=(uint8_t)prefs_owner(layout,prefs,r->x/2,r->y/2,touch_initialized&&drawn,subtitle_visible(),selecting,menu);
                    if(owner[id]>=2)gesture_begin(id,owner[id],r->x/2,r->y/2,d->timeStamp);
                }
                active[id]=1;
                gesture_move(id,r->x/2,r->y/2,d->timeStamp);
            }
            for(unsigned i=0;i<256;i++)if(active[i]&&!seen[i]){
                active[i]=0;
                if(owner[i]>=2)gesture_end(i,d->timeStamp);
            }
            touch_stamp=d->timeStamp;touch_initialized=1;
        }
        unsigned out=0;
        for(unsigned i=0;i<count;i++){
            if(owner[d->report[i].id]>=2)continue;
            if(out!=i)d->report[out]=d->report[i];
            out++;
        }
        d->reportNum=out;
    }
    render_ui_publish();
    sceKernelUnlockLwMutex(&touch_lock,1);
}
static int touch_peek(SceUInt32 port,SceTouchData *d,SceUInt32 n){
    int rc=TAI_CONTINUE(int,peek_ref,port,d,n);filter_touch(port,d,rc,n);return rc;
}
static int touch_read(SceUInt32 port,SceTouchData *d,SceUInt32 n){
    int rc=TAI_CONTINUE(int,read_ref,port,d,n);filter_touch(port,d,rc,n);return rc;
}
static int frame_ok(const SceDisplayFrameBuf *f,VtcFrameKey *key){
    if(!f || !f->base || f->size<sizeof(*f) || f->width!=960 || f->height!=544 || f->pitch<960 || f->pitch>2048 || f->pixelformat!=0)return 0;
    SceKernelMemBlockInfo m={0};m.size=sizeof(m);
    if(sceKernelGetMemBlockInfoByAddr(f->base,&m)<0 || (m.access&(SCE_KERNEL_MEMORY_ACCESS_R|SCE_KERNEL_MEMORY_ACCESS_W))!=(SCE_KERNEL_MEMORY_ACCESS_R|SCE_KERNEL_MEMORY_ACCESS_W))return 0;
    VtcFrameKey k={(uintptr_t)f->base,(uintptr_t)m.mappedBase,m.mappedSize};
    if(!vtc_frame_bounds(k.base,k.mapped,k.bytes,f->pitch))return 0;
    *key=k;return 1;
}
static void rect(const SceDisplayFrameBuf *f,unsigned x,unsigned y,unsigned w,unsigned h,uint32_t color){
    color|=0xff000000u; /* All painted overlay pixels are opaque. */
    if(f==&menu_canvas){if(!vtmc_clip(&x,&y,&w,&h,f->height))return;}
    if(x>=f->width||y>=f->height)return;
    if(w>f->width-x)w=f->width-x;
    if(h>f->height-y)h=f->height-y;
    uint32_t *base=(uint32_t*)f->base;
    for(unsigned j=y;j<y+h;j++)for(unsigned i=x;i<x+w;i++)base[j*f->pitch+i]=color;
}
static void border(const SceDisplayFrameBuf *f,unsigned x,unsigned y,unsigned w,unsigned h,uint32_t color){
    if(w<4||h<4)return;
    rect(f,x,y,w,2,color);rect(f,x,y+h-2,w,2,color);
    rect(f,x,y,2,h,color);rect(f,x+w-2,y,2,h,color);
}
static void label(const SceDisplayFrameBuf *f,unsigned x,unsigned y,VtcLabel a,uint32_t color){
    for(unsigned j=0;j<a.h;j++)for(unsigned i=0;i<a.w;i++)
        if((a.bits[j*(a.w/8)+i/8]>>(7-i%8))&1u)rect(f,x+i,y+j,1,1,color);
}
static void center_label(const SceDisplayFrameBuf *f,unsigned x,unsigned y,unsigned w,unsigned h,VtcLabel a,uint32_t color){
    label(f,x+(w>a.w?(w-a.w)/2:0),y+(h>a.h?(h-a.h)/2:0),a,color);
}
static void tile(const SceDisplayFrameBuf *f,unsigned x,unsigned y,unsigned w,unsigned h,VtcLabel a,uint32_t bg){
    rect(f,x,y,w,h,bg);center_label(f,x,y,w,h,a,0xfff7f7f7u);
}
static void plus_minus(const SceDisplayFrameBuf *f,unsigned x,unsigned y,unsigned w,int plus){
    rect(f,x,y,w,48,0xff4b3e30u);
    rect(f,x+w/2-10,y+22,20,4,0xffffffffu);
    if(plus)rect(f,x+w/2-2,y+14,4,20,0xffffffffu);
}
static void gear_icon(const SceDisplayFrameBuf *f,unsigned x,unsigned y,uint32_t bg){
    rect(f,x,y,42,42,bg);
    rect(f,x+17,y+7,8,28,0xffeeeeeeu);rect(f,x+7,y+17,28,8,0xffeeeeeeu);
    rect(f,x+11,y+11,20,20,0xffeeeeeeu);
    rect(f,x+15,y+15,12,12,bg);
    rect(f,x+9,y+9,5,5,0xffeeeeeeu);rect(f,x+28,y+9,5,5,0xffeeeeeeu);
    rect(f,x+9,y+28,5,5,0xffeeeeeeu);rect(f,x+28,y+28,5,5,0xffeeeeeeu);
}
static void panel_close_icon(const SceDisplayFrameBuf *f,VtcPrefs p,uint32_t fg,uint32_t bg){
    unsigned x=p.px+p.pw-PREF_CLOSE_W,y=p.py;
    rect(f,x,y,PREF_CLOSE_W,PREF_CLOSE_H,bg);
    for(unsigned i=0;i<14;i++){
        rect(f,x+13+i,y+9+i,3,3,fg);
        rect(f,x+26-i,y+9+i,3,3,fg);
    }
}
static void meter(const SceDisplayFrameBuf *f,unsigned x,unsigned y,unsigned value,unsigned max){
    rect(f,x,y,100,8,0xff4b3e30u);rect(f,x,y,100*value/max,8,0xffc4b25eu);
}
static void draw_menu(const SceDisplayFrameBuf *f,VtcPrefs p,VtcLayout v,int region_active){
    rect(f,196,22,600,444+VT_MENU_SHIFT,0xff101b26u);
    border(f,196,22,600,444+VT_MENU_SHIFT,0xff73604au);
    label(f,218,45,label_settings,0xfff4f4f4u);
    tile(f,690,36,86,44,label_close,0xff86683au);
    tile(f,218,92,170,44,label_region_use,region_active&&layout_has_region(v)?0xff786022u:0xff493e32u);
    tile(f,398,92,170,44,label_full,region_active&&layout_has_region(v)?0xff493e32u:0xff786022u);
    tile(f,578,92,172,44,label_region_edit,0xff493e32u);
#ifdef VTH_OFFLINE_TRIAL
    unsigned hm=__atomic_load_n(&hook_mode,__ATOMIC_ACQUIRE),notice=__atomic_load_n(&hook_notice,__ATOMIC_ACQUIRE),why=__atomic_load_n(&hook_failure,__ATOMIC_ACQUIRE),available=__atomic_load_n(&hook_available,__ATOMIC_ACQUIRE),has_line=__atomic_load_n(&hook_has_line,__ATOMIC_ACQUIRE);
    VtcLabel fail=why==HD_MEMORY?label_hook_mem:why==HD_CORE?label_hook_core:why==HD_PACK?label_hook_pack:why==HD_DB?label_hook_db:why==HD_SITE?label_hook_site:why==HD_QUERY?label_hook_query:label_hook_fail;
    VtcLabel sub=why?fail:hm==VTH_OFF?label_hook_disabled:hm==VTH_PAUSED?label_hook_paused:!available?label_hook_wait:!has_line?label_hook_wait:notice==2?label_hook_miss:label_hook_ready;
    label(f,218,149,label_hook_settings,0xfff7f7f7u);
    label(f,218,174,sub,0xffd8c6a7u);
    tile(f,398,146,170,44,available&&hm==VTH_AUTO?label_hook_auto_on:label_hook_auto_off,available&&hm==VTH_AUTO?0xff42652au:0xff493e32u);
    tile(f,578,146,172,44,label_hook_translate,available&&has_line&&(hm==VTH_AUTO||hm==VTH_MANUAL)?0xff42652au:0xff555555u);
#ifdef VTH_PERSIST
    label(f,218,210,label_fuzzy,0xfff7f7f7u);
    plus_minus(f,398,198,82,0);plus_minus(f,666,198,84,1);
    unsigned fv=vto_fuzzy_threshold(__atomic_load_n(&hook_fuzzy,__ATOMIC_ACQUIRE));
    uint32_t fc=available?0xffd8c6a7u:0xff999999u;
    if(!fv)center_label(f,480,198,186,44,label_fuzzy_off,fc);
    else {VtcLabel digits[]={label_hex0,label_hex1,label_hex2,label_hex3,label_hex4,label_hex5,label_hex6,label_hex7,label_hex8,label_hex9};unsigned x=550;
        if(fv==100){label(f,x,213,digits[1],fc);x+=13;}
        label(f,x,213,digits[(fv/10)%10],fc);label(f,x+13,213,digits[fv%10],fc);label(f,x+26,210,label_percent,fc);}
#endif
#else
    label(f,218,156,label_input,0xfff7f7f7u);
    center_label(f,420,146,330,44,label_image,0xfff7f7f7u);
#endif
    label(f,218,210+VT_MENU_SHIFT,label_effort,0xfff7f7f7u);
    VtcLabel options[]={label_none,label_low,label_medium,label_high};
    for(unsigned i=0;i<4;i++)tile(f,402+i*88,200+VT_MENU_SHIFT,82,44,options[i],p.effort==i?0xff786022u:0xff493e32u);
    label(f,218,266+VT_MENU_SHIFT,label_font,0xfff7f7f7u);meter(f,420,277+VT_MENU_SHIFT,p.font-16,20);
    plus_minus(f,548,254+VT_MENU_SHIFT,90,0);plus_minus(f,666,254+VT_MENU_SHIFT,84,1);
    label(f,218,320+VT_MENU_SHIFT,label_theme,0xfff7f7f7u);
    tile(f,548,310+VT_MENU_SHIFT,202,44,p.light?label_light:label_dark,0xff493e32u);
    tile(f,218,364+VT_MENU_SHIFT,532,44,label_reset_short,0xff493e32u);
    label(f,218,424+VT_MENU_SHIFT,label_hint,0xffd8c6a7u);
#ifdef VTH_PERSIST
    unsigned ps=__atomic_load_n(&prefs_status,__ATOMIC_ACQUIRE);
    VtcLabel pl=ps==2?label_prefs_failed:settings_revision!=settings_saved?label_prefs_pending:label_prefs_saved;
    if(ps||settings_revision!=settings_saved)label(f,750-pl.w,446+VT_MENU_SHIFT,pl,ps==2?0xffe5a064u:0xffd8c6a7u);
#endif
#ifdef VTH_OFFLINE_TRIAL
    unsigned failure=__atomic_load_n(&hook_failure,__ATOMIC_ACQUIRE);
    if(failure){
        uint32_t d=__atomic_load_n(&hook_detail,__ATOMIC_ACQUIRE);
        VtcLabel hex[]={label_hex0,label_hex1,label_hex2,label_hex3,label_hex4,label_hex5,label_hex6,label_hex7,label_hex8,label_hex9,label_hexa,label_hexb,label_hexc,label_hexd,label_hexe,label_hexf};
        label(f,218,446+VT_MENU_SHIFT,label_hook_diag,0xfff7f7f7u);
        for(unsigned i=0;i<8;i++)label(f,218+label_hook_diag.w+10+i*13,446+VT_MENU_SHIFT,hex[(d>>(28-4*i))&15u],0xfff7f7f7u);
    }
#endif
}
static void draw_menu_cached(const SceDisplayFrameBuf *f,const SceDisplayFrameBuf *submitted,VtcFrameKey key,VtcPrefs p,VtcLayout v,int region_active,uint64_t now){
    const unsigned h=444u+VT_MENU_SHIFT;
    if(!menu_canvas.base||!vtmc_blit_bounds(f->width,f->height,f->pitch,h)){
        draw_menu(f,p,v,region_active);return;
    }
    VtmcKey k={.words={p.effort,p.font,p.light,(unsigned)region_active,(unsigned)layout_has_region(v),settings_revision,settings_saved}};
    uint64_t period=0;
#ifdef VTH_OFFLINE_TRIAL
    k.words[7]=__atomic_load_n(&hook_mode,__ATOMIC_ACQUIRE);k.words[8]=__atomic_load_n(&hook_notice,__ATOMIC_ACQUIRE);
    k.words[9]=__atomic_load_n(&hook_failure,__ATOMIC_ACQUIRE);k.words[10]=__atomic_load_n(&hook_available,__ATOMIC_ACQUIRE);
    k.words[11]=__atomic_load_n(&hook_has_line,__ATOMIC_ACQUIRE);k.words[12]=__atomic_load_n(&hook_detail,__ATOMIC_ACQUIRE);
#ifdef VTH_PERSIST
    k.words[13]=__atomic_load_n(&hook_fuzzy,__ATOMIC_ACQUIRE);k.words[14]=__atomic_load_n(&prefs_status,__ATOMIC_ACQUIRE);
#endif
#endif
    if(vtmc_refresh(&menu_cache,&k,now,period)){
        menu_canvas.height=h;draw_menu(&menu_canvas,p,v,region_active);
        menu_cache.key=k;menu_cache.stamp=now;menu_cache.valid=1;
    }
    VtcFrameKey check={0};
    if(!running||!ui_enabled||ui_state==4||!menu||!frame_ok(f,&check)||!vtc_frame_key_equal(key,check)||
       submitted->base!=f->base||submitted->pitch!=f->pitch||submitted->width!=f->width||submitted->height!=f->height||submitted->pixelformat!=f->pixelformat){
        menu_cache.valid=0;return;
    }
    const uint32_t *src=menu_canvas.base;uint32_t *dst=f->base;
    for(unsigned y=0;y<h;y++)sceClibMemcpy(dst+(VTMC_Y+y)*f->pitch+VTMC_X,src+y*VTMC_W,VTMC_W*4u);
}
static int render_ui_get(uint64_t now,VtcUiSnapshot *out){
    (void)now;
    return vt_ui_read(&render_ui_publication,out)?1:0;
}
static int display_submit(const SceDisplayFrameBuf *f,SceDisplaySetBufSync sync){
    /* Serialize our own drawing only. Never block another game submit on us.
       This is not a GPU fence and cannot pin game-owned framebuffer memory. */
    if(__sync_lock_test_and_set(&render_busy,1))return TAI_CONTINUE(int,display_ref,f,sync);
    int painted=0,clean=0;
    VtcFrameKey key={0},check={0};
    uint64_t now=(uint64_t)sceKernelGetSystemTimeWide();
    if(!running||!ui_enabled||!frame_ok(f,&key)){
        vtc_frame_reset(&frame_gate);outline_active=0;vt_ui_snapshot_clear(&render_ui_cache);menu_cache.valid=0;
    }else{
        SceDisplayFrameBuf fb=*f;
        if(vtc_frame_observe(&frame_gate,key,fb.pitch,(unsigned)sync,now)){
            int mode=ui_state,snapshot_result=0;VtcUiSnapshot snap;
            if(mode==4){clean=1;outline_active=0;vt_ui_snapshot_clear(&render_ui_cache);menu_cache.valid=0;}
            else if((snapshot_result=render_ui_get(now,&snap))!=0){
                VtcLayout v=snap.layout,box=snap.draft;VtcPrefs pp=snap.prefs;
                int selecting_now=snap.selecting,dragging_now=snap.dragging,menu_now=snap.menu,region_now=snap.region;
                int adjusting=snap.adjusting;
                if(!running||!ui_enabled||ui_state==4||(snapshot_result==2&&snap.epoch!=__atomic_load_n(&render_ui_epoch,__ATOMIC_ACQUIRE))||
                   !layout_valid(v)||!prefs_valid(pp)||!frame_ok(&fb,&check)||!vtc_frame_key_equal(key,check)||
                   f->base!=fb.base||f->pitch!=fb.pitch||f->width!=fb.width||f->height!=fb.height||f->pixelformat!=fb.pixelformat){
                    vtc_frame_reset(&frame_gate);outline_active=0;vt_ui_snapshot_clear(&render_ui_cache);menu_cache.valid=0;
                }else{
                    const SceDisplayFrameBuf *dstf=&fb;
                    unsigned bx=v.bx,by=v.by;
                    if(selecting_now && box.w>=4&&box.h>=4&&box.x<960&&box.y<544&&box.w<=960-box.x&&box.h<=544-box.y)
                        border(dstf,box.x,box.y,box.w,box.h,0xff55ff55u);
                    if(adjusting&&subtitle_visible()){
                        /* Update preview geometry at most 30 Hz. Paint only a
                           thin outline on each new frame, so it won't flicker. */
                        if(!outline_active||now<outline_stamp||now-outline_stamp>=VTC_OUTLINE_INTERVAL_US){outline_prefs=pp;outline_stamp=now;outline_active=1;}
                        VtcPrefs p=outline_prefs;
                        border(dstf,p.px,p.py,p.pw,p.ph,0xff55ff55u);
                        rect(dstf,p.px+p.pw-10,p.py+p.ph-10,8,8,0xff55ff55u);
                    }else{
                        outline_active=0;
                        if(sceKernelTryLockLwMutex(&panel_lock,1)>=0){
                            if(vth_visible(&hybrid)&&vtc_panel_safe(pp,rendered_w,rendered_h,page,pages)){
                                const uint8_t *p=panel+page*(rendered_w/8)*rendered_h;
                                uint32_t *base=(uint32_t*)dstf->base;
                                uint32_t fg=pp.light?0xff222222u:0xfff7f7f7u,bg=pp.light?0xfff5f3eeu:0xff201b16u;
                                for(unsigned y=0;y<pp.ph;y++){
                                    unsigned sy=y*rendered_h/pp.ph;
                                    const uint8_t *row=p+sy*(rendered_w/8);
                                    uint32_t *dst=base+(pp.py+y)*dstf->pitch+pp.px;
                                    for(unsigned x=0;x<pp.pw;x++){
                                        unsigned sx=pp.pw==rendered_w?x:x*rendered_w/pp.pw;
                                        /* Opaque only: never read the game pixel during drawing. */
                                        dst[x]=(row[sx/8]>>(7-sx%8))&1u?fg:bg;
                                    }
                                }
                                rect(dstf,pp.px+pp.pw/2-22,pp.py+8,44,3,fg);
                                panel_close_icon(dstf,pp,fg,bg);
                                for(unsigned i=0;i<18;i++){
                                    rect(dstf,pp.px+pp.pw-4-i,pp.py+pp.ph-4,2,2,fg);
                                    rect(dstf,pp.px+pp.pw-4,pp.py+pp.ph-4-i,2,2,fg);
                                }
                            }
                            sceKernelUnlockLwMutex(&panel_lock,1);
                        }
                    }
                    uint32_t color=mode==1?0xff207fdau:mode==3?0xff4040c0u:0xff65502au;
                    rect(dstf,bx,by,VTC_BUTTON_W,VTC_BUTTON_H,dragging_now?0xff55ff55u:0xffeeeeeeu);
                    rect(dstf,bx+2,by+2,VTC_BUTTON_W-4,VTC_BUTTON_H-4,color);
                    center_label(dstf,bx,by,64,64,mode==1?label_working:label_translate,0xffffffffu);
                    painted=1;
                    unsigned rx=bx+11,ry=by+VTC_REGION_OFFSET;
                    if(selecting_now)tile(dstf,rx,ry,VTC_REGION_SIZE,VTC_REGION_SIZE,label_cancel,0xff493e32u);
                    else gear_icon(dstf,rx,ry,0xff493e32u);
                    if(region_now&&v.w)rect(dstf,rx+33,ry+3,6,6,settings_revision==settings_saved?0xff55ff55u:0xff55bfffu);
                    if(selecting_now){rect(dstf,194,0,572,36,0xff201b16u);center_label(dstf,194,0,572,36,label_select,0xffffffffu);}
                    if(menu_now)draw_menu_cached(dstf,f,key,pp,v,region_now,now);
                    else menu_cache.valid=0;
                }
            }
        }
        if(frame_gate.stable<VTC_STABLE_FRAMES){vt_ui_snapshot_clear(&render_ui_cache);menu_cache.valid=0;}
    }
    int rc=TAI_CONTINUE(int,display_ref,f,sync);
    drawn=rc>=0 && painted;
    if(rc<0){vtc_frame_reset(&frame_gate);outline_active=0;vt_ui_snapshot_clear(&render_ui_cache);menu_cache.valid=0;}
    if(rc>=0 && clean)clean_frames++;
    __sync_lock_release(&render_busy);
    return rc;
}
static void release_ui(void){
    ui_enabled=0;drawn=0;render_ui_change();
    if(read_hook>=0){taiHookRelease(read_hook,read_ref);read_hook=-1;}
    if(peek_hook>=0){taiHookRelease(peek_hook,peek_ref);peek_hook=-1;}
    if(display_hook>=0){taiHookRelease(display_hook,display_ref);display_hook=-1;}
}
static int install_ui(void){
    /* Only documented main-module imports; fail closed if no touch hook.
       No system-wide hooks and no forcing game touch sampling. */
    display_hook=taiHookFunctionImport(&display_ref,TAI_MAIN_MODULE,0x4FAACD11,0x7A410B64,display_submit);
    if(display_hook<0)return display_hook;
    peek_hook=taiHookFunctionImport(&peek_ref,TAI_MAIN_MODULE,0x3E4F4A81,0xFF082DF0,touch_peek);
    read_hook=taiHookFunctionImport(&read_ref,TAI_MAIN_MODULE,0x3E4F4A81,0x169A1D58,touch_read);
    if(peek_hook<0 && read_hook<0){int rc=peek_hook;release_ui();return rc;}
    ui_enabled=1;return 0;
}
static uint32_t last_logged=~0u;
static int32_t last_logged_rc;
/* Local file is best effort: retail games may deny ux0:data access. Never
   write to savedata or change permissions to obtain a diagnostic. */
static void report(uint32_t code,int32_t rc) {
    stage=code;stage_rc=rc;
    if(code==last_logged && rc==last_logged_rc)return;
    last_logged=code;last_logged_rc=rc;
    char msg[]="stage=00000000 rc=00000000\n";
    const char *hex="0123456789abcdef";
    for(unsigned i=0;i<8;i++){msg[6+i]=hex[(code>>(28-4*i))&15u];msg[18+i]=hex[((uint32_t)rc>>(28-4*i))&15u];}
    SceUID fd=sceIoOpen("ux0:data/psv_translate_capture_v08.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0600);
    if(fd>=0){sceIoWrite(fd,msg,sizeof(msg)-1);sceIoClose(fd);}
}
/* A weak import may be unresolved on an offline game. Do not call a stub
   that returns via a null PC; same guard principle as Rubi vjo_import.h. */
static int import_ready(const volatile uint32_t *p) {
    uint32_t a=p[0],b=p[1];
    return !((a==0xE24FC008u && (b==0xE3A0F000u || b==0xE12FFF1Eu)) || (a==0xE3E00000u && b==0xE12FFF1Eu));
}
#define READY(fn) import_ready((const volatile uint32_t *)(uintptr_t)(fn))
static int net_ready(void) {
    return READY(sceNetSocket)&&READY(sceNetInit)&&READY(sceNetTerm)&&READY(sceNetSetsockopt)&&READY(sceNetConnect)&&READY(sceNetGetsockopt)&&READY(sceNetSend)&&READY(sceNetRecv)&&READY(sceNetSocketClose)&&READY(sceNetEpollCreate)&&READY(sceNetEpollControl)&&READY(sceNetEpollWait)&&READY(sceNetEpollDestroy);
}
static void put_u32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(24-i*8));}
#if !defined(VTH_PERSIST) || !defined(PSV_REMOTE)
static uint32_t get_u32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
#endif
static int free_user(void) {
    SceKernelFreeMemorySizeInfo i={0};i.size=sizeof(i);
    return sceKernelGetFreeMemorySize(&i)<0 ? -1 : i.size_user;
}
static int wait_socket(int s, int event, uint64_t until) {
    int ep=sceNetEpollCreate("vtc",0);if(ep<0)return -1;
    SceNetEpollEvent e={0};e.events=(unsigned)event;e.data.fd=s;
    int rc=-1;
    if(sceNetEpollControl(ep,SCE_NET_EPOLL_CTL_ADD,s,&e)>=0) {
        while(running && (uint64_t)sceKernelGetSystemTimeWide()<until) {
            SceNetEpollEvent ready={0};
            int n=sceNetEpollWait(ep,&ready,1,0);
            if(n>0) { if(ready.events&(unsigned)event){rc=0;break;}
                      if(ready.events&(SCE_NET_EPOLLERR|SCE_NET_EPOLLHUP)) break; }
            else if(n<0 && n!=(int)SCE_NET_ERROR_EINTR) break;
            sceKernelDelayThread(10000);
        }
    }
    sceNetEpollDestroy(ep);return rc;
}
static int raw_send(int s,const uint8_t *buf,unsigned len,uint64_t until) {
    while(len && running && (uint64_t)sceKernelGetSystemTimeWide()<until) {
        unsigned n=len>16384u?16384u:len;int rc=sceNetSend(s,buf,n,0);
        if(rc>0){buf+=rc;len-=(unsigned)rc;}
        else if(rc==(int)SCE_NET_ERROR_EAGAIN || rc==(int)SCE_NET_ERROR_EINTR) {
            if(wait_socket(s,SCE_NET_EPOLLOUT,until)<0)return -1;
        } else return -1;
    }
    return len? -1:0;
}
#ifdef PSV_REMOTE
/* BearSSL is allocation-free. One worker owns this connection context;
   no game heap, no OS-wide TLS replacement, no plaintext fallback. */
static br_ssl_client_context tls_client;
static br_x509_minimal_context tls_unused;
static br_x509_knownkey_context tls_pin;
static br_sslio_context tls_io;
static unsigned char tls_buffer[BR_SSL_BUFSIZE_BIDI];
static int tls_fd;
static uint64_t tls_deadline;
static int tls_read(void *ctx,unsigned char *buf,size_t len){
    (void)ctx;
    while(running && (uint64_t)sceKernelGetSystemTimeWide()<tls_deadline){
        int n=sceNetRecv(tls_fd,buf,len,0);
        if(n>0)return n;
        if(n!=(int)SCE_NET_ERROR_EAGAIN&&n!=(int)SCE_NET_ERROR_EINTR)return -1;
        if(wait_socket(tls_fd,SCE_NET_EPOLLIN,tls_deadline)<0)return -1;
    }
    return -1;
}
static int tls_write(void *ctx,const unsigned char *buf,size_t len){
    (void)ctx;
    return raw_send(tls_fd,buf,(unsigned)len,tls_deadline)==0?(int)len:-1;
}
static int tls_start(int s,uint64_t until){
    unsigned char seed[32];
    static const uint16_t suites[]={BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256};
    static const br_ec_public_key key={BR_EC_secp256r1,(unsigned char*)remote_point,sizeof(remote_point)};
    if(sceKernelGetRandomNumber(seed,sizeof(seed))<0)return -1;
    br_ssl_client_init_full(&tls_client,&tls_unused,0,0);
    br_x509_knownkey_init_ec(&tls_pin,&key,BR_KEYTYPE_SIGN);
    br_ssl_engine_set_x509(&tls_client.eng,&tls_pin.vtable);
    br_ssl_engine_set_versions(&tls_client.eng,BR_TLS12,BR_TLS12);
    br_ssl_engine_set_suites(&tls_client.eng,suites,1);
    br_ssl_engine_set_buffer(&tls_client.eng,tls_buffer,sizeof(tls_buffer),1);
    br_ssl_engine_inject_entropy(&tls_client.eng,seed,sizeof(seed));
    memset(seed,0,sizeof(seed));
    if(!br_ssl_client_reset(&tls_client,REMOTE_HOST,0))return -1;
    tls_fd=s;tls_deadline=until;
    br_sslio_init(&tls_io,&tls_client.eng,tls_read,0,tls_write,0);
    return 0;
}
#endif
static int send_bytes(int s,const uint8_t *buf,unsigned len,uint64_t until){
#ifdef PSV_REMOTE
    if(s!=tls_fd)return -1;
    tls_deadline=until;
    if(br_sslio_write_all(&tls_io,buf,len)<0||br_sslio_flush(&tls_io)<0){report(48,br_ssl_engine_last_error(&tls_client.eng));return -1;}
    return 0;
#else
    return raw_send(s,buf,len,until);
#endif
}
static int open_socket(void) {
    int loaded=sceSysmoduleIsLoaded(SCE_SYSMODULE_NET);
    if(loaded<0){int rc=sceSysmoduleLoadModule(SCE_SYSMODULE_NET);if(rc<0){report(2,rc);return -1;}}
    if(!net_ready()){report(3,-1);return -1;}
    int s=sceNetSocket("vtc",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,SCE_NET_IPPROTO_TCP);
    if(s!=(int)SCE_NET_ERROR_ENOTINIT || owned_net){if(s<0)report(4,s);return s;}
    /* On an offline title, initialize its own SceNet pool only on explicit capture.
       It stays valid through process lifetime, not freed between jobs. */
    int free=free_user();if(!vtc_fits(free,VTC_NET_POOL)){report(5,free);return -1;}
    void *mem=0;net_pool=sceKernelAllocMemBlock("vtcNet",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,VTC_NET_POOL,0);
    if(net_pool<0){report(6,net_pool);return -1;}
    int rc=sceKernelGetMemBlockBase(net_pool,&mem);if(rc<0){report(7,rc);sceKernelFreeMemBlock(net_pool);net_pool=-1;return -1;}
    SceNetInitParam p={mem,VTC_NET_POOL,0};
    rc=sceNetInit(&p);if(rc<0){report(8,rc);sceKernelFreeMemBlock(net_pool);net_pool=-1;return -1;}
    owned_net=1;
    s=sceNetSocket("vtc",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,SCE_NET_IPPROTO_TCP);if(s<0)report(4,s);return s;
}
static int connect_socket(int s,uint64_t until) {
    int one=1;int rc=sceNetSetsockopt(s,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&one,sizeof(one));if(rc<0){report(9,rc);return -1;}
    SceNetSockaddrIn addr={0};addr.sin_len=sizeof(addr);addr.sin_family=SCE_NET_AF_INET;
    /* Use the compiled network-order bytes; avoid inet_pton return-value ambiguity. */
    unsigned port_number=VTC_PORT;
#ifdef PSV_REMOTE
#ifdef PSV_DESKTOP
    if(vtc_ipv4(REMOTE_HOST,(unsigned char*)&addr.sin_addr)<0){
        if(!READY(sceNetResolverCreate)||!READY(sceNetResolverStartNtoa)||!READY(sceNetResolverDestroy))return -1;
        int resolver=sceNetResolverCreate("vtcDNS",0,0);
        if(resolver<0)return -1;
        rc=sceNetResolverStartNtoa(resolver,REMOTE_HOST,&addr.sin_addr,2000000,1,0);
        sceNetResolverDestroy(resolver);if(rc<0)return -1;
    }
#elif defined(REMOTE_IPV4_BYTES)
    const uint8_t host[4]=REMOTE_IPV4_BYTES;uint8_t *ip=(uint8_t*)&addr.sin_addr;
    for(unsigned i=0;i<4;i++)ip[i]=host[i];
#else
    if(!READY(sceNetResolverCreate)||!READY(sceNetResolverStartNtoa)||!READY(sceNetResolverDestroy))return -1;
    int resolver=sceNetResolverCreate("vtcDNS",0,0);
    if(resolver<0){report(47,resolver);return -1;}
    rc=sceNetResolverStartNtoa(resolver,REMOTE_HOST,&addr.sin_addr,2000000,1,0);
    sceNetResolverDestroy(resolver);
    if(rc<0){report(47,rc);return -1;}
#endif
    port_number=REMOTE_PORT;
#else
    const uint8_t host[4]=VTC_HOST_BYTES;uint8_t *ip=(uint8_t*)&addr.sin_addr;
    for(unsigned i=0;i<4;i++)ip[i]=host[i];
#endif
    uint8_t *port=(uint8_t*)&addr.sin_port;port[0]=(uint8_t)(port_number>>8);port[1]=(uint8_t)port_number;
    rc=sceNetConnect(s,(const SceNetSockaddr*)&addr,sizeof(addr));
    if(rc<0 && rc!=(int)SCE_NET_ERROR_EISCONN) {
        if(rc!=(int)SCE_NET_ERROR_EINPROGRESS && rc!=(int)SCE_NET_ERROR_EALREADY && rc!=(int)SCE_NET_ERROR_EAGAIN){report(10,rc);return -1;}
        if(wait_socket(s,SCE_NET_EPOLLOUT,until)<0){report(11,-1);return -1;}
        int error=0;unsigned n=sizeof(error);
        rc=sceNetGetsockopt(s,SCE_NET_SOL_SOCKET,SCE_NET_SO_ERROR,&error,&n);if(rc<0 || error){report(12,rc<0?rc:error);return -1;}
    }
#ifdef PSV_REMOTE
    return tls_start(s,until);
#else
    return 0;
#endif
}
static int recv_bytes(int s,uint8_t *buf,unsigned len,uint64_t until) {
#ifdef PSV_REMOTE
    if(s!=tls_fd)return -1;
    tls_deadline=until;
    if(br_sslio_read_all(&tls_io,buf,len)<0){report(48,br_ssl_engine_last_error(&tls_client.eng));return -1;}
    return 0;
#else
    while(len && running && (uint64_t)sceKernelGetSystemTimeWide()<until){
        int n=sceNetRecv(s,buf,len,0);
        if(n>0){buf+=n;len-=(unsigned)n;}
        else if(n==(int)SCE_NET_ERROR_EAGAIN || n==(int)SCE_NET_ERROR_EINTR){if(wait_socket(s,SCE_NET_EPOLLIN,until)<0)return -1;}
        else return -1;
    }
    return len?-1:0;
#endif
}
static int init_title(void){
    if(!READY(sceAppMgrAppParamGetString))return -1;
    char id[32]={0};
    if(sceAppMgrAppParamGetString(sceKernelGetProcessId(),12,id,sizeof(id))<0)return -1;
    for(unsigned i=0;i<9;i++)if(!((id[i]>='A'&&id[i]<='Z')||(id[i]>='0'&&id[i]<='9')))return -1;
    if(id[9])return -1;
    for(unsigned i=0;i<9;i++)title_id[i]=id[i];
    return 0;
}
/* Persist on the Mac by title; no attempt to write game savedata. Only the
   worker performs socket I/O; do not hold input/render locks while waiting. */
#ifdef VTH_PERSIST
static int sync_local_prefs(int save){
    uint32_t a[18]={0};unsigned revision;
    if(sceKernelLockLwMutex(&touch_lock,1,0)<0)return -1;
    if(gesture>=0||selecting){sceKernelUnlockLwMutex(&touch_lock,1);return -1;}
    revision=settings_revision;
    if(save){const uint32_t values[]={layout.bx,layout.by,layout.x,layout.y,layout.w,layout.h,prefs.px,prefs.py,prefs.pw,prefs.ph,prefs.font,startup_policy_rc?100u:vtp_fuzzy_override(__atomic_load_n(&hook_fuzzy,__ATOMIC_ACQUIRE)),prefs.light,prefs.input,prefs.effort,(unsigned)!!use_region,__atomic_load_n(&hook_mode,__ATOMIC_ACQUIRE),policy_generation};memcpy(a,values,sizeof(a));}
    sceKernelUnlockLwMutex(&touch_lock,1);
    int rc=vtb_client_prefs(a,save);if(rc){__atomic_store_n(&prefs_status,rc==VTB_NO_SELECTION&&!save?0u:2u,__ATOMIC_RELEASE);return rc;}
    if(sceKernelLockLwMutex(&touch_lock,1,0)<0)return -1;
    if(save)settings_saved=revision;
    else if(!settings_revision&&gesture<0&&!selecting){render_ui_change();layout=(VtcLayout){a[0],a[1],a[2],a[3],a[4],a[5]};prefs=(VtcPrefs){a[6],a[7],a[8],a[9],a[10],a[11]&255u,a[12],a[13],a[14]};use_region=a[15];if(!startup_policy_rc){startup_fuzzy=vtp_effective_fuzzy(a,policy_generation,startup_fuzzy);if(a[17]==policy_generation&&startup_mode!=VTH_OFF&&a[16]!=VTH_OFF)startup_mode=a[16];}}
    __atomic_store_n(&prefs_status,1u,__ATOMIC_RELEASE);
    render_ui_publish();
    sceKernelUnlockLwMutex(&touch_lock,1);return 0;
}
#else
static int sync_layout(int save){
    if(!title_id[0])return -1;
    VtcLayout v;VtcPrefs pp;unsigned revision;
    if(sceKernelLockLwMutex(&touch_lock,1,0)<0)return -1;
    if(gesture>=0){sceKernelUnlockLwMutex(&touch_lock,1);return -1;}
    v=layout;pp=prefs;revision=settings_revision;
    sceKernelUnlockLwMutex(&touch_lock,1);
    uint8_t req[141]={'V','T','S','3'},reply[61]={0};
    for(unsigned i=0;i<64;i++)req[4+i]=(uint8_t)VTC_TOKEN[i];
    for(unsigned i=0;i<12;i++)req[68+i]=(uint8_t)title_id[i];
    req[80]=save?'S':'G';
    const unsigned a[PREF_FIELDS]={v.bx,v.by,v.x,v.y,v.w,v.h,pp.px,pp.py,pp.pw,pp.ph,pp.font,100,pp.light,pp.input,pp.effort};
    for(unsigned i=0;i<PREF_FIELDS;i++)put_u32(req+81+4*i,a[i]);
    int s=open_socket();if(s<0)return -1;
    uint64_t until=(uint64_t)sceKernelGetSystemTimeWide()+VTC_TIMEOUT;
    int ok=connect_socket(s,until)==0 && send_bytes(s,req,sizeof(req),until)==0 &&
        recv_bytes(s,reply,sizeof(reply),until)==0 && reply[0]=='K';
    sceNetSocketClose(s);
    if(!ok)return -1;
    VtcLayout got={get_u32(reply+1),get_u32(reply+5),get_u32(reply+9),get_u32(reply+13),get_u32(reply+17),get_u32(reply+21)};
    VtcPrefs gp={get_u32(reply+25),get_u32(reply+29),get_u32(reply+33),get_u32(reply+37),get_u32(reply+41),get_u32(reply+45),get_u32(reply+49),get_u32(reply+53),get_u32(reply+57)};
    if(!layout_valid(got)||!prefs_valid(gp))return -1;
    gp.opacity=100; /* Legacy protocol field: never re-enable blending. */
    if(sceKernelLockLwMutex(&touch_lock,1,0)<0)return -1;
    if(save){settings_saved=revision;}
    else if(revision==settings_revision && !settings_revision && gesture<0 && !selecting&&!menu){render_ui_change();layout=got;prefs=gp;use_region=layout_has_region(got);}
    else if(!settings_revision){sceKernelUnlockLwMutex(&touch_lock,1);return -1;}
    render_ui_publish();
    sceKernelUnlockLwMutex(&touch_lock,1);
    return 0;
}
#endif
static int transmit(const uint8_t *pixels,const VtcInfo *info,int s,unsigned input,unsigned effort) {
    uint64_t start=(uint64_t)sceKernelGetSystemTimeWide(),until=start+VTC_TIMEOUT;
    if(connect_socket(s,until)<0)return -1;
    uint8_t header[VTC_HEADER_BYTES+8];vtc_header(header,VTC_TOKEN,info);
    header[3]='2';put_u32(header+VTC_HEADER_BYTES,input);put_u32(header+VTC_HEADER_BYTES+4,effort);
    if(send_bytes(s,header,sizeof(header),until)<0 || send_bytes(s,pixels,info->w*info->h,until)<0)return -1;
    /* Receiver stores the frame before ACK. Wait bounded; do not block the game thread. */
    uint8_t ack=0;
    /* Full payload was sent. An absent ACK is ambiguous, not a reason to
       submit the image again. Recover via the same job ID. */
    if(recv_bytes(s,&ack,1,until)<0)return 1;
    if(ack!='K')return -1;
    uint32_t us=(uint32_t)((uint64_t)sceKernelGetSystemTimeWide()-start);
    uint8_t metrics[5]={'T',(uint8_t)(us>>24),(uint8_t)(us>>16),(uint8_t)(us>>8),(uint8_t)us};
    (void)send_bytes(s,metrics,sizeof(metrics),until);
    return 0;
}
#if defined(VTC_OCR_PROBE) || defined(VTC_AUTO_OCR)
static int auto_flag_present(void);
#endif

#ifdef VTC_LOCAL_OCR
#define VTC_TEXT_MAX 3072
/* Send the recognised line instead of the screenshot: same connect, token and
   ACK handshake as transmit(), only the payload differs. The caller then polls
   for the result exactly as it does for an image. */
static int transmit_text(const char *text,unsigned len,const VtcInfo *info,int s) {
    if(!text||!len)return -1;
    if(len>VTC_TEXT_MAX)len=VTC_TEXT_MAX;
    uint64_t start=(uint64_t)sceKernelGetSystemTimeWide(),until=start+VTC_TIMEOUT;
    if(connect_socket(s,until)<0)return -1;
    uint8_t header[76];
    header[0]='V';header[1]='T';header[2]='T';header[3]='1';
    for(unsigned i=0;i<64;i++)header[4+i]=(uint8_t)VTC_TOKEN[i];
    put_u32(header+68,(uint32_t)info->sequence);
    put_u32(header+72,len);
    if(send_bytes(s,header,sizeof(header),until)<0)return -1;
    if(send_bytes(s,(const uint8_t*)text,len,until)<0)return -1;
    uint8_t ack=0;
    if(recv_bytes(s,&ack,1,until)<0)return 1;
    if(ack!='K')return -1;
    return 0;
}
#endif

static int capture(uint32_t job) {
    /* Initialize network outside the frame-copy timing and before memory preflight. */
    int sock=open_socket();if(sock<0)return -1;
    /* Older display firmware can write a trailing word beyond the public struct. */
    struct { SceDisplayFrameBuf fb; uint32_t extra[2]; } ext={0};
    ext.fb.size=sizeof(SceDisplayFrameBuf);
    SceUID block=-1;uint8_t *pixels=0;int result=-1;
    int rc=sceDisplayGetFrameBuf(&ext.fb,SCE_DISPLAY_SETBUF_NEXTFRAME);
    if(rc<0 || !ext.fb.base){report(20,rc<0?rc:-1);goto done;}
    SceDisplayFrameBuf f=ext.fb;
    VtcInfo r={0};r.fw=f.width;r.fh=f.height;
    r.x=0;r.y=0;r.w=f.width;r.h=f.height;
    unsigned input=1,effort=1;
    if(sceKernelLockLwMutex(&touch_lock,1,0)>=0){
        VtcLayout v=layout_capture(layout,use_region);effort=prefs.effort;sceKernelUnlockLwMutex(&touch_lock,1);
        if(v.w&&layout_valid(v)){r.x=v.x;r.y=v.y;r.w=v.w;r.h=v.h;}
    }
    if(!vtc_valid(&r,f.pitch,f.pixelformat)){report(21,(int32_t)f.pixelformat);goto done;}
    unsigned bytes=vtc_page_round(r.w*r.h);int before=free_user();if(!vtc_fits(before,bytes)){report(22,before);goto done;}
    block=sceKernelAllocMemBlock("vtcCapture",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,bytes,0);
    if(block<0){report(23,block);goto done;}
    rc=sceKernelGetMemBlockBase(block,(void**)&pixels);if(rc<0){report(24,rc);goto done;}
    int after=free_user();if(!vtc_fits(after,0)){report(25,after);goto done;}
    /* Check the complete framebuffer mapping, not just its base; no kernel reads. */
    SceKernelMemBlockInfo mapping={0};mapping.size=sizeof(mapping);
    size_t needed=((size_t)(r.y+r.h-1)*f.pitch+r.x+r.w)*vtc_bpp(f.pixelformat);
    rc=sceKernelGetMemBlockInfoByAddr(f.base,&mapping);if(rc<0 || !(mapping.access&SCE_KERNEL_MEMORY_ACCESS_R)){report(26,rc<0?rc:-1);goto done;}
    uintptr_t base=(uintptr_t)f.base, start=(uintptr_t)mapping.mappedBase;
    if(base<start || base-start>mapping.mappedSize || needed>mapping.mappedSize-(base-start)){report(27,-1);goto done;}
    uint64_t t=(uint64_t)sceKernelGetSystemTimeWide();
    if(vtc_copy(pixels,bytes,f.base,needed,f.pitch,f.pixelformat,&r)<0){report(28,-1);goto done;}
    r.capture_us=(uint32_t)((uint64_t)sceKernelGetSystemTimeWide()-t);
    r.free_before=(uint32_t)before;r.free_after=(uint32_t)after;r.sequence=job;
    /* Network transfer is not part of the clean-frame interval. */
    if(ui_state==4&&sceKernelLockLwMutex(&panel_lock,1,0)>=0){vth_ai_clean(&hybrid,hybrid.pending[VTH_AI],0);subtitle_update();ui_state=1;sceKernelUnlockLwMutex(&panel_lock,1);}
    if(cancel_request||!running)goto done;
#ifdef VTC_LOCAL_OCR
    /* Local OCR mode: recognise the frame here and send the text instead of the
       screenshot. If recognition yields nothing the image is sent as usual, so
       this mode can only remove work from the PC, never break a capture. */
    {
        static int ocr_started;
        if(!ocr_started){ocr_started=1;int irc=vtc_ocr_init();if(irc<0)vtc_ocr_write_status("init",irc,0,0);}
        result=-1;
        if(vtc_ocr_ready()){
            static char ocr_text[VTC_TEXT_MAX];
            uint64_t t0=(uint64_t)sceKernelGetSystemTimeWide();
            /* pixels is the packed LUMA buffer vtc_copy() produced (1 byte per pixel). */
            int n=vtc_ocr_read_grey(pixels,r.w,r.h,(size_t)r.w,ocr_text,sizeof(ocr_text));
            unsigned ms=(unsigned)(((uint64_t)sceKernelGetSystemTimeWide()-t0)/1000u);
            vtc_ocr_write_status("ocr",n,ms,ocr_text);
            if(n>0)result=transmit_text(ocr_text,(unsigned)n,&r,sock);
        }
        if(result<0)result=transmit(pixels,&r,sock,input,effort);
        rc=result;
    }
#else
    rc=transmit(pixels,&r,sock,input,effort);
#endif
    report(rc<0?29:30,rc);result=rc;
done:
    if(block>=0)sceKernelFreeMemBlock(block);
    sceNetSocketClose(sock);
    return result;
}
/* Fetch only the exact capture's bounded bitmap. The server does the font
   shaping and line wrapping; no untrusted UTF-8 parsing on the Vita. */
/* A normal AI response and a geometry reflow are different operations.
 * Reflow must never make an older AI result win over a newer Hook result. */
static uint32_t shown_ai_job;
static int poll_result(uint32_t job,VthTicket ticket,VthReflow reflow){
    VtcPrefs pp;
    if(sceKernelLockLwMutex(&touch_lock,1,0)<0)return -1;
    pp=prefs;
    sceKernelUnlockLwMutex(&touch_lock,1);
    if(!prefs_valid(pp))return -1;
    unsigned page_bytes=pp.pw/8*pp.ph;
    int s=open_socket();if(s<0)return -1;
    uint64_t until=(uint64_t)sceKernelGetSystemTimeWide()+VTC_TIMEOUT;
    uint8_t req[84]={'V','T','R','2'},reply[2]={0};
    for(unsigned i=0;i<64;i++)req[4+i]=(uint8_t)VTC_TOKEN[i];
    put_u32(req+68,job);
    put_u32(req+72,pp.pw);put_u32(req+76,pp.ph);put_u32(req+80,pp.font);
    int rc=-1;
    if(connect_socket(s,until)==0 && send_bytes(s,req,sizeof(req),until)==0 && recv_bytes(s,reply,2,until)==0){
        if(reply[0]=='P' && reply[1]==0)rc=0;
        else if(reply[0]=='E' && reply[1]==0)rc=-2;
        else if(reply[0]=='R' && reply[1]>0 && reply[1]<=VTC_PANEL_PAGES &&
            recv_bytes(s,incoming,reply[1]*page_bytes,until)==0){
            if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
                VthBitmap b={pp.pw,pp.ph,pp.font,reply[1],reply[1]*page_bytes};
                int accepted=reflow.id?vth_reflow(&hybrid,reflow,b,incoming,panel,sizeof(panel)):
                    (!cancel_request&&running&&vth_publish(&hybrid,ticket,b,incoming,panel,sizeof(panel)));
                if(accepted){panel_metadata(b);shown_ai_job=job;}
                sceKernelUnlockLwMutex(&panel_lock,1);rc=accepted?1:-3;
            }
        }
    }
    sceNetSocketClose(s);return rc;
}
#ifdef VTH_OFFLINE_TRIAL
/* Single Hook worker owns capture polling, broker/SQLite, source text and
 * staging bitmap. No network or shared renderer operations under I/O locks. */
#ifdef VTH_GENERIC_HOOKS
static size_t local_call_match(void *ctx,char *key,size_t n){return vth_local_call_match(ctx,key,n);}
static int local_fragment_exact(void *ctx,const char *key,size_t n){
    VtoGameLookup *g=ctx;size_t matched=0;
    return vto_lookup_layout(&g->worker.db,key,n,g->worker.out,sizeof(g->worker.out),&matched,0,0);
}
static int local_fragment_prefix(void *ctx,const char *key,size_t n){
    VtoGameLookup *g=ctx;return vto_has_prefix(&g->worker.db,key,n);
}
static void local_fragment_invalidate(void){
    if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
        local_line_len=0;
        if(local_line_id!=UINT32_MAX)vth_dialogue(&hybrid,++local_line_id);
        hybrid.hook_due=0;
        __atomic_store_n(&hook_has_line,0,__ATOMIC_RELEASE);
        sceKernelUnlockLwMutex(&panel_lock,1);
    }
}
#endif
static void local_accept_line(size_t n){
    if(!n||n>VTO_SERVICE_KEY||!vto_utf8(local_latest,n))return;
    if(n==local_line_len&&!memcmp(local_line,local_latest,n))return;
    if(sceKernelLockLwMutex(&panel_lock,1,0)<0)return;
    if(local_line_id!=UINT32_MAX){
        memcpy(local_line,local_latest,n);local_line_len=n;
        vth_dialogue(&hybrid,++local_line_id);
        __atomic_store_n(&hook_has_line,1,__ATOMIC_RELEASE);
        vth_skip_changed(&local_skip,(uint64_t)sceKernelGetSystemTimeWide());
    }
    sceKernelUnlockLwMutex(&panel_lock,1);
}
static void local_poll_line(void){
    size_t n;
#ifdef VTH_GENERIC_HOOKS
    if(vth_fragment_active()){
        /* Consume ordered events before scheduling the existing query. The
         * latest valid complete line still wins while skipping pages. */
        for(unsigned i=0;i<VTF_QUEUE;i++){
            uint64_t us=0;n=0;
            int rc=vth_fragment_poll(local_latest,sizeof(local_latest),&n,&us);
            if(!rc)break;
            if(rc<0){vtf_clear(&local_fragments);local_fragment_invalidate();continue;}
            int action=vtf_assemble(&local_fragments,local_latest,&n,us,local_fragment_exact,local_fragment_prefix,&local_db);
            if(action==VTF_HOLD)local_fragment_invalidate();
            else if(action==VTF_READY)local_accept_line(n);
        }
        if(vtf_expired(&local_fragments,sceKernelGetSystemTimeWide())){
            vtf_clear(&local_fragments);local_fragment_invalidate();
            __atomic_store_n(&hook_notice,2u,__ATOMIC_RELEASE);
        }
        return;
    }
    if(vth_call_active())n=vth_call_poll(local_latest,sizeof(local_latest),local_call_match,&local_db);
    else
#endif
    n=vth_site_poll(local_latest,sizeof(local_latest));
#ifdef VTH_GENERIC_HOOKS
    if(n==VTH_CALL_REJECT){local_fragment_invalidate();return;}
#endif
    local_accept_line(n);
}
static int local_snapshot(VtcPrefs *p){
    if(sceKernelLockLwMutex(&touch_lock,1,0)<0)return 0;
    *p=prefs;sceKernelUnlockLwMutex(&touch_lock,1);return prefs_valid(*p);
}
static void local_reflow(void){
    if(!local_text_len||!take_reflow(VTH_HOOK))return;
    VthReflow r={0};VtcPrefs p;
    if(!local_snapshot(&p))return;
    if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
        if(hybrid.shown.source==VTH_HOOK&&hybrid.shown.id==local_shown_id)r=vth_reflow_begin(&hybrid);
        sceKernelUnlockLwMutex(&panel_lock,1);
    }
    VthBitmap b;VthRenderReport rr;
    if(!r.id||!vth_text_render(local_text,local_text_len,p,vth_font_read,0,local_staging,sizeof(local_staging),&b,&rr))return;
    if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
        if(running&&vth_reflow(&hybrid,r,b,local_staging,panel,sizeof(panel)))panel_metadata(b);
        sceKernelUnlockLwMutex(&panel_lock,1);
    }
}
#ifdef VTH_GENERIC_HOOKS
/* Native captures wake immediately. Retain a bounded watchdog for missed
 * notifications, memory checks, and UI state. CALL selection has timed
 * candidate/learning logic, so keep its original polling cadence. */
static void local_wait(void){
    SceUID event=__atomic_load_n(&hook_wake_event,__ATOMIC_ACQUIRE);
    if(event<0||vth_call_active()){sceKernelDelayThread(30000);return;}
    SceUInt timeout=100000;
    uint64_t now=sceKernelGetSystemTimeWide();
    if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
        if(local_line_len&&(hybrid.hook_due||__atomic_load_n(&hook_request,__ATOMIC_ACQUIRE))){
            unsigned remain=vth_skip_remaining(&local_skip,now);
            if(__atomic_load_n(&hook_request,__ATOMIC_ACQUIRE)||!remain)remain=1000;
            if(remain<timeout)timeout=remain;
        }
        sceKernelUnlockLwMutex(&panel_lock,1);
    }
    if(local_fragments.n&&now>=local_fragments.us){
        uint64_t elapsed=now-local_fragments.us;
        uint64_t remain=elapsed>=VTF_IDLE_US?1000:VTF_IDLE_US-elapsed;
        if(remain<timeout)timeout=(SceUInt)remain;
    }
    if(sceKernelLockLwMutex(&touch_lock,1,0)>=0){
        if(reflow_deadline>now&&!menu&&gesture<0&&reflow_deadline-now<timeout)timeout=(SceUInt)(reflow_deadline-now);
        sceKernelUnlockLwMutex(&touch_lock,1);
    }
    if(running){
        int rc=sceKernelWaitEventFlag(event,1,SCE_EVENT_WAITOR|SCE_EVENT_WAITCLEAR_PAT,0,&timeout);
        /* An unexpected event error must not turn into a busy loop. */
        if(rc<0&&(uint32_t)rc!=(uint32_t)SCE_KERNEL_ERROR_WAIT_TIMEOUT)sceKernelDelayThread(30000);
    }
}
#endif
static int local_thread(SceSize args,void *argp){
    (void)args;(void)argp;
    int ready=0,site=0,configured=0;
    if(!running||!ui_enabled)goto done;
    unsigned initial_mode=VTH_AUTO,fuzzy=0;
#ifdef VTH_POLICY
#ifdef VTH_PERSIST
    int policy_rc=startup_policy_rc;initial_mode=startup_mode;fuzzy=startup_fuzzy;
#else
    int policy_rc=vtb_client_policy(&initial_mode,&fuzzy);if(policy_rc){hook_diagnose(HD_CORE,policy_rc);goto done;}
#endif
    if(policy_rc){hook_diagnose(HD_CORE,policy_rc);goto done;}
    __atomic_store_n(&hook_mode,initial_mode,__ATOMIC_RELEASE);
    if(initial_mode==VTH_OFF){hook_diagnose(HD_NONE,0);goto done;}
#endif
    int mem=free_user();
    if(!vtc_fits(mem,VTO_GAME_HEAP_BYTES)){hook_diagnose(HD_MEMORY,mem);goto done;}
    if(!vto_game_open(&local_db,"ux0:data/VitaTranslateOffline",title_id,1)){
        unsigned reason=local_db.state==VTO_GAME_LOW_MEMORY?HD_MEMORY:local_db.state==VTO_GAME_NO_SELECTION?HD_PACK:local_db.state==VTO_GAME_OPEN_DENIED?HD_CORE:HD_DB;
        hook_diagnose(reason,local_db.detail?local_db.detail:-(int)local_db.state);goto done;
    }
    ready=1;
    local_db.worker.fuzzy=fuzzy;
    if(!running)goto done;
    int sr=vth_site_open(title_id);if(sr!=VTH_SITE_ACTIVE){hook_diagnose(HD_SITE,sr);goto done;}
    site=1;
    if(sceKernelLockLwMutex(&panel_lock,1,0)<0){hook_diagnose(HD_LOCK,-1);goto done;}
    vth_configure(&hybrid,(VthMode)initial_mode,1,1,local_db.generation);subtitle_update();
    configured=1;
    __atomic_store_n(&hook_available,1,__ATOMIC_RELEASE);
    sceKernelUnlockLwMutex(&panel_lock,1);
    while(running&&vtc_fits(free_user(),0)){
#ifdef VTH_GENERIC_HOOKS
        /* Snapshot before draining captures, so a concurrent arrival cannot
         * be mistaken for part of the current fuzzy request. */
        uint32_t query_epoch=__atomic_load_n(&native_epoch,__ATOMIC_ACQUIRE);
#endif
        local_poll_line();VthTicket t={0};VtcPrefs p;
#ifdef VTH_PERSIST
        unsigned query_fuzzy=0;
#endif
        if(local_snapshot(&p)&&sceKernelLockLwMutex(&panel_lock,1,0)>=0){
            int manual=__atomic_exchange_n(&hook_request,0,__ATOMIC_ACQ_REL)!=0;
            if(local_line_len&&vth_skip_ready(&local_skip,(uint64_t)sceKernelGetSystemTimeWide(),manual))t=vth_hook_take(&hybrid,manual);
#ifdef VTH_PERSIST
            query_fuzzy=__atomic_load_n(&hook_fuzzy,__ATOMIC_ACQUIRE);
#endif
            sceKernelUnlockLwMutex(&panel_lock,1);
        }
        if(t.id){
#ifdef VTH_PERSIST
            local_db.worker.fuzzy=query_fuzzy;
#endif
#ifdef VTH_GENERIC_HOOKS
            if(vth_call_active())local_db.worker.fuzzy=0;
#endif
            VthBitmap b;VthRenderReport rr;
            VthStatus status;
#ifdef VTH_GENERIC_HOOKS
            status=vth_local_query_cancel(&local_db,t,local_line,local_line_len,p,vth_font_read,0,local_staging,sizeof(local_staging),&b,&rr,local_query_cancel,&query_epoch);
#else
            status=vth_local_query(&local_db,t,local_line,local_line_len,p,vth_font_read,0,local_staging,sizeof(local_staging),&b,&rr);
#endif
            /* Drop a result if a newer captured line arrived while querying. */
            local_poll_line();
            if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){
                if(running&&status==VTH_OK&&vth_publish(&hybrid,t,b,local_staging,panel,sizeof(panel))){
                    local_text_len=local_db.reply.length;memcpy(local_text,local_db.reply.text,local_text_len);local_shown_id=t.id;
                    panel_metadata(b);hook_diagnose(HD_NONE,0);__atomic_store_n(&hook_notice,1,__ATOMIC_RELEASE);
                }else if(running&&status==VTH_CANCELLED){
                    /* A raw event may decode to a duplicate. If the old
                     * ticket is still current after polling, retry it. */
                    if(vth_cancel(&hybrid,t)&&local_line_len){
                        if(hybrid.mode==VTH_AUTO)hybrid.hook_due=1;
                        else if(hybrid.mode==VTH_MANUAL)__atomic_store_n(&hook_request,1,__ATOMIC_RELEASE);
                    }
                }else if(running&&status!=VTH_OK&&vth_finish_error(&hybrid,t,status)){
                    if(status!=VTH_MISSING)hook_diagnose(HD_QUERY,local_db.reply.status);
                    else hook_diagnose(HD_NONE,0);
                    __atomic_store_n(&hook_notice,status==VTH_MISSING?2u:3u,__ATOMIC_RELEASE);
                }
                sceKernelUnlockLwMutex(&panel_lock,1);
            }
        }
        local_reflow();
#ifdef VTH_GENERIC_HOOKS
        local_wait();
#else
        sceKernelDelayThread(30000);
#endif
    }
    if(running)hook_diagnose(HD_MEMORY,free_user());
done:
    __atomic_store_n(&hook_available,0,__ATOMIC_RELEASE);
    __atomic_store_n(&hook_has_line,0,__ATOMIC_RELEASE);
    if(configured&&sceKernelLockLwMutex(&panel_lock,1,0)>=0){vth_configure(&hybrid,VTH_OFF,0,0,0);subtitle_update();sceKernelUnlockLwMutex(&panel_lock,1);}
    __atomic_store_n(&hook_notice,3,__ATOMIC_RELEASE);
    /* Broker CLOSE must be executed by its owner thread. If site release
     * cannot finish, module_stop retries after the thread has joined. */
    if(site)vth_site_close();
    if(ready)vto_game_close(&local_db);
    return 0;
}
#endif
#if defined(VTC_OCR_PROBE) || defined(VTC_AUTO_OCR)
/* Auto mode toggle, a file so it can be flipped without a rebuild or UI work.
   Also gates the on-device OCR: with automatic reading off, recognition is only
   worth doing when the player asks for a translation. */
static int auto_flag_present(void){
    SceUID fd=sceIoOpen("ux0:data/VitaTranslateOffline/auto-on",SCE_O_RDONLY,0);
    if(fd<0)return 0;
    sceIoClose(fd);
    return 1;
}
#endif
#ifdef VTC_AUTO_OCR
/* FNV-1a over every 8th pixel of the selected region: cheap enough for the idle
   tick, and stable for as long as the same line stays on screen. */
static uint32_t auto_hash_now(void){
    struct { SceDisplayFrameBuf fb; uint32_t extra[2]; } ext={0};
    ext.fb.size=sizeof(SceDisplayFrameBuf);
    if(sceDisplayGetFrameBuf(&ext.fb,SCE_DISPLAY_SETBUF_NEXTFRAME)<0||!ext.fb.base)return 0;
    SceDisplayFrameBuf f=ext.fb;
    const uint8_t *base=(const uint8_t*)f.base;
    VtcInfo r={0};
    r.fw=f.width;r.fh=f.height;r.x=0;r.y=0;r.w=f.width;r.h=f.height;
    if(sceKernelLockLwMutex(&touch_lock,1,0)>=0){
        VtcLayout v=layout_capture(layout,use_region);
        sceKernelUnlockLwMutex(&touch_lock,1);
        if(v.w&&layout_valid(v)){r.x=v.x;r.y=v.y;r.w=v.w;r.h=v.h;}
    }
    if(!vtc_valid(&r,f.pitch,f.pixelformat))return 0;
    unsigned bpp=vtc_bpp(f.pixelformat);
    uint32_t h=2166136261u;
    for(unsigned y=0;y<r.h;y+=8u){
        const uint8_t *row=base+((size_t)(r.y+y)*f.pitch+r.x)*bpp;
        for(unsigned x=0;x<r.w;x+=8u)
            h=(h^vtc_gray(row+(size_t)x*bpp,f.pixelformat))*16777619u;
    }
    return h?h:1u;
}
#endif

static void manual_translate(void){
    touch_request=0;cancel_request=0;
    if(sceKernelLockLwMutex(&touch_lock,1,0)>=0){clear_reflow();sceKernelUnlockLwMutex(&touch_lock,1);}
    uint32_t job=(uint32_t)sceKernelGetSystemTimeWide()|0x80000000u;
    if(job==last_job)job++;
    last_job=job;
    VthTicket ticket={0,VTH_NONE};
    if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){ticket=vth_ai_manual(&hybrid);if(ticket.id)vth_ai_clean(&hybrid,ticket,1);subtitle_update();sceKernelUnlockLwMutex(&panel_lock,1);}
    if(!ticket.id){ui_state=3;return;}
    ui_state=4;uint32_t prev=clean_frames;
    for(int i=0;i<100 && running && !cancel_request && clean_frames==prev;i++)sceKernelDelayThread(10000);
    int rc=-1;
    if(cancel_request || !running)goto finish;
    if(clean_frames==prev){report(40,-1);goto finish;}
    /* Keep button hidden until capture copies a clean submitted frame. */
    rc=capture(job);
    if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){vth_ai_clean(&hybrid,ticket,0);subtitle_update();sceKernelUnlockLwMutex(&panel_lock,1);}
    if(rc<0||cancel_request||!running)goto finish;
    ui_state=1;
    /* If ACK was lost, probe the existing job for a bounded recovery window.
       Never upload again. Retry only transient result-fetch failures. */
    uint64_t until=(uint64_t)sceKernelGetSystemTimeWide()+(rc==1?UINT64_C(45000000):UINT64_C(250000000));
    unsigned failures=0;
    rc=-1;
    while(running && !cancel_request && (uint64_t)sceKernelGetSystemTimeWide()<until){
        rc=poll_result(job,ticket,(VthReflow){0});
        if(rc==1||rc==-2||rc==-3)break;
        if(rc<0){if(++failures>=3)break;}else failures=0;
        /* Poll every ~200 ms while the server works: a 1 s granularity added up to
           a full second of dead time between "translation ready" and "shown". */
        for(int i=0;i<10 && running && !cancel_request;i++)sceKernelDelayThread(20000);
    }
finish:
    if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){if(cancel_request||!running)vth_cancel(&hybrid,ticket);else if(rc!=1)vth_finish_error(&hybrid,ticket,VTH_FAILED);subtitle_update();sceKernelUnlockLwMutex(&panel_lock,1);}
    if(cancel_request || !running)ui_state=0;
    else if(rc==1){report(41,0);ui_state=0;}
    else {report(42,-1);ui_state=3;}
}
/* VTP1 + token + stage + signed error + last attempted job; server returns
   N or C followed by a 32-bit job id. Only a new explicit C can capture. */
#ifndef PSV_REMOTE
static int poll_command(void) {
    int s=open_socket();if(s<0)return -1;
    uint64_t until=(uint64_t)sceKernelGetSystemTimeWide()+1500000u;
    uint8_t packet[80]={'V','T','P','1'},reply[5]={0};
    for(unsigned i=0;i<64;i++)packet[4+i]=(uint8_t)VTC_TOKEN[i];
    put_u32(packet+68,stage);put_u32(packet+72,(uint32_t)stage_rc);put_u32(packet+76,last_job);
    int rc=-1;
    if(connect_socket(s,until)==0){
        if(send_bytes(s,packet,sizeof(packet),until)==0 && recv_bytes(s,reply,sizeof(reply),until)==0)rc=0;
        else report(13,-1);
    }
    sceNetSocketClose(s);
    if(rc<0)return -1;
    if(reply[0]=='C'){
        uint32_t job=get_u32(reply+1);
        if(job && job!=last_job){last_job=job;capture(job);}
    } else if(reply[0]!='N')return -1;
    if(!last_job)report(14,0);
    return 0;
}
#endif
static int thread_main(SceSize args,void *argp) {
    (void)args;(void)argp;report(1,0);
    sceKernelDelayThread(1500000);
    int has_title=init_title()==0;
#ifdef VTH_PERSIST
    if(has_title){startup_policy_rc=vtb_client_policy_revision(&startup_mode,&startup_fuzzy,&policy_generation);sync_local_prefs(0);__atomic_store_n(&hook_mode,startup_mode,__ATOMIC_RELEASE);__atomic_store_n(&hook_fuzzy,vto_fuzzy_threshold(startup_fuzzy),__ATOMIC_RELEASE);}
#endif
    menu_cache_init();
    /* No UI hooks are installed yet, so this is the initial producer. */
    render_ui_publish();
    int ui_rc=install_ui();report(ui_rc<0?43:44,ui_rc);
#ifdef PSV_DESKTOP
    network_ready=prepare_network()==0;
    if(!network_ready)report(50,-1);
#endif
#ifndef VTH_PERSIST
    int loaded=0;
#endif
#ifdef VTH_OFFLINE_TRIAL
    if(running&&ui_rc>=0&&has_title&&
#ifdef VTH_GENERIC_HOOKS
       vtb_title_allowed(title_id)&&
#else
       !memcmp(title_id,"PCSG01157",10)&&
#endif
       vtc_fits(free_user(),64*1024)){
#ifdef VTH_PERSIST
        int gate=vth_startup_gate(startup_policy_rc,startup_mode,vtb_client_probe);
        if(gate!=0){
            if(gate!=VTH_START_DISABLED)hook_diagnose(gate==VTB_NO_SELECTION?HD_PACK:gate==VTB_FORMAT||gate==VTB_IO?HD_DB:HD_CORE,gate);
        }else if(running)
#endif
        {
#ifdef VTH_GENERIC_HOOKS
        __atomic_store_n(&hook_wake_event,sceKernelCreateEventFlag("vtHookWake",0,0,0),__ATOMIC_RELEASE);
#endif
        hook_worker=sceKernelCreateThread("vtHook",local_thread,0x10000100,64*1024,0,0,0);
        if(hook_worker>=0&&sceKernelStartThread(hook_worker,0,0)<0){sceKernelDeleteThread(hook_worker);hook_worker=-1;}
        if(hook_worker>=0)hook_started=1;
        }
    }
#endif
    uint64_t next_sync=0;
#ifdef VTH_PERSIST
    unsigned save_revision=0,save_failures=0;
#endif
    /* If touch UI unavailable the existing Mac-triggered path remains usable. */
    unsigned ticks=0;
    while(running) {
#ifdef VTH_PERSIST
        uint64_t stamp=(uint64_t)sceKernelGetSystemTimeWide();
        if(has_title&&settings_revision!=settings_saved&&stamp>=next_sync){
            unsigned revision=settings_revision;
            if(revision!=save_revision){save_revision=revision;save_failures=0;}
            if(save_failures<3){
                int rc=sync_local_prefs(1);report(45,rc);
                if(rc==VTB_IO||rc==VTB_FORMAT)save_failures=3;
                else if(rc)save_failures++;
                else save_failures=0;
            }
            next_sync=stamp+500000u;
        }
#endif
        if(touch_request && ui_enabled){
#ifdef PSV_DESKTOP
            if(!network_ready){network_ready=prepare_network()==0;}
            if(!network_ready){touch_request=0;report(50,-1);ui_state=3;}
            else
#endif
            {manual_translate();ticks=0;}
        }
        if(take_reflow(VTH_AI)){
            VthReflow reflow={0};uint32_t job=0;
            if(sceKernelLockLwMutex(&panel_lock,1,0)>=0){if(hybrid.shown.source==VTH_AI){job=shown_ai_job;reflow=vth_reflow_begin(&hybrid);}sceKernelUnlockLwMutex(&panel_lock,1);}
            if(reflow.id&&job&&poll_result(job,(VthTicket){0},reflow)!=1)report(49,-1);
        }
#ifndef VTH_PERSIST
        uint64_t now=(uint64_t)sceKernelGetSystemTimeWide();
#ifdef PSV_DESKTOP
        if(!network_ready){sceKernelDelayThread(100000);continue;}
#endif
        if(ui_enabled&&has_title&&(ui_state==0||ui_state==3)&&!selecting&&now>=next_sync){
            if(settings_revision!=settings_saved){
                if(sync_layout(1)==0){loaded=1;report(45,0);}
                else report(45,-1);
                next_sync=now+5000000u;
            }else if(!loaded){
                loaded=sync_layout(0)==0;
                report(46,loaded?0:-1);
                next_sync=now+10000000u;
            }
        }
#endif
        #ifndef PSV_REMOTE
        if(!ui_enabled && ticks++%50==0)poll_command();
        #else
        (void)ticks;
        #endif
#ifdef VTC_AUTO_OCR
        /* Auto mode: no hook needed. Sample the selected region cheaply, and when
           it has changed and then settled, trigger the same path the 譯 button
           uses. Toggle by creating ux0:data/VitaTranslateOffline/auto-on. */
        {
            static uint32_t sample, committed;
            static uint64_t changed;
            static int auto_on = -1;
            static unsigned probes;
            uint64_t t = (uint64_t)sceKernelGetSystemTimeWide();
            if (auto_on < 0 || (++probes % 20u) == 0u) auto_on = auto_flag_present();
            if (auto_on && ui_enabled && !touch_request && !cancel_request && !selecting &&
                ui_state == 0 && has_title) {
                uint32_t h = auto_hash_now();
                if (h) {
                    if (h != sample) { sample = h; changed = t; }
                    else if (h != committed && t - changed >= 300000u) {
                        committed = h;
                        touch_request = 1;
                    }
                }
            }
        }
#endif
        sceKernelDelayThread(100000);
    }
#ifdef VTH_PERSIST
    if(has_title&&settings_revision!=settings_saved&&settings_revision!=save_revision)sync_local_prefs(1);
#endif
    return 0;
}
int module_start(SceSize argc,const void *args) {
    (void)argc;(void)args;running=1;
    vth_init(&hybrid);
    if(!vtc_fits(free_user(),32*1024))return SCE_KERNEL_START_NO_RESIDENT;
    if(sceKernelCreateLwMutex(&touch_lock,"vtcTouch",0,0,0)<0)return SCE_KERNEL_START_NO_RESIDENT;
    if(sceKernelCreateLwMutex(&panel_lock,"vtcPanel",0,0,0)<0){sceKernelDeleteLwMutex(&touch_lock);return SCE_KERNEL_START_NO_RESIDENT;}
    locks_ready=1;
    worker=sceKernelCreateThread("vtcWorker",thread_main,0x10000100,32*1024,0,0,0);
    if(worker<0){report(15,worker);goto failed;}
    if(sceKernelStartThread(worker,0,0)<0){sceKernelDeleteThread(worker);worker=-1;goto failed;}
    return SCE_KERNEL_START_SUCCESS;
failed:
    locks_ready=0;sceKernelDeleteLwMutex(&panel_lock);sceKernelDeleteLwMutex(&touch_lock);return SCE_KERNEL_START_NO_RESIDENT;
}
int module_stop(SceSize argc,const void *args) {
    (void)argc;(void)args;running=0;ui_enabled=0;drawn=0;render_ui_change();
#if defined(VTH_OFFLINE_TRIAL) && defined(VTH_GENERIC_HOOKS)
    hook_wake();
#endif
    if(worker>=0){unsigned timeout=6000000;if(sceKernelWaitThreadEnd(worker,0,&timeout)<0)return SCE_KERNEL_STOP_FAIL;sceKernelDeleteThread(worker);worker=-1;}
#ifdef VTH_OFFLINE_TRIAL
    if(hook_worker>=0){unsigned timeout=6000000;if(sceKernelWaitThreadEnd(hook_worker,0,&timeout)<0)return SCE_KERNEL_STOP_FAIL;sceKernelDeleteThread(hook_worker);hook_worker=-1;}
    if(hook_started&&vth_site_close()!=VTH_SITE_OFF)return SCE_KERNEL_STOP_FAIL;
#endif
    /* Do not terminate a game-owned network session. If we own it, release only
       at explicit unload; normal game exit reclaims the process's memory. */
    release_ui();
    /* Do not free the owned cache while an in-flight display callback can
       still use it. Refuse unload if ownership cannot be acquired. */
    if(__sync_lock_test_and_set(&render_busy,1))return SCE_KERNEL_STOP_FAIL;
    if(menu_cache_block>=0){
        if(sceKernelFreeMemBlock(menu_cache_block)<0){__sync_lock_release(&render_busy);return SCE_KERNEL_STOP_FAIL;}
        menu_cache_block=-1;menu_canvas.base=0;
    }
    __sync_lock_release(&render_busy);
#if defined(VTH_OFFLINE_TRIAL) && defined(VTH_GENERIC_HOOKS)
    SceUID event=__atomic_exchange_n(&hook_wake_event,-1,__ATOMIC_ACQ_REL);
    if(event>=0)sceKernelDeleteEventFlag(event);
#endif
    if(locks_ready){locks_ready=0;sceKernelDeleteLwMutex(&panel_lock);sceKernelDeleteLwMutex(&touch_lock);}
    if(owned_net){if(sceNetTerm()<0)return SCE_KERNEL_STOP_FAIL;owned_net=0;if(net_pool>=0)sceKernelFreeMemBlock(net_pool);net_pool=-1;}
    return SCE_KERNEL_STOP_SUCCESS;
}
