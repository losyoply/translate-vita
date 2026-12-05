#include "hybrid_state.h"
#include <string.h>

static VthTicket none(void){return (VthTicket){0,VTH_NONE};}
int vth_ticket_valid(VthTicket t){return t.id&&(t.source==VTH_AI||t.source==VTH_HOOK);}
static int same(VthTicket a,VthTicket b){return vth_ticket_valid(a)&&a.id==b.id&&a.source==b.source;}
static int current(const VthState *s,VthTicket t){return s&&vth_ticket_valid(t)&&same(s->pending[t.source],t);}
static int hook_ready(const VthState *s){return s->compatible&&s->pack_ready&&(s->mode==VTH_AUTO||s->mode==VTH_MANUAL);}
static void invalidate(VthState *s,VthSource source){if(vth_ticket_valid(s->pending[source]))s->status[source]=VTH_CANCELLED;s->pending[source]=none();if(source==VTH_AI)s->clean=0;}
void vth_init(VthState *s){if(s)memset(s,0,sizeof(*s));}
VthMode vth_default_mode(int saved_mode,int compatible,int pack_ready){if(saved_mode>=VTH_OFF&&saved_mode<=VTH_PAUSED)return (VthMode)saved_mode;return compatible&&pack_ready?VTH_AUTO:VTH_OFF;}
int vth_configure(VthState *s,VthMode mode,int compatible,int pack_ready,uint32_t generation){
    if(!s||(unsigned)mode>VTH_PAUSED||(pack_ready&&!generation))return 0;
    unsigned changed=s->pack_generation!=generation||s->compatible!=(unsigned)!!compatible||s->pack_ready!=(unsigned)!!pack_ready;
    if(changed||s->mode!=mode){
        invalidate(s,VTH_HOOK);s->hook_due=0;
        /* Drop old pack subtitles, but never erase an AI result. Pause and
         * manual mode retain an already displayed result. */
        if((changed||mode==VTH_OFF)&&s->shown.source==VTH_HOOK)vth_hide(s);
        if(mode==VTH_OFF||!compatible)s->dialogue=0;
        s->mode=mode;s->compatible=!!compatible;s->pack_ready=!!pack_ready;s->pack_generation=generation;
        s->hook_due=hook_ready(s)&&mode==VTH_AUTO&&s->dialogue;
    }
    return 1;
}
int vth_dialogue(VthState *s,uint32_t line){
    if(!s||!s->compatible||s->mode==VTH_OFF||!line||line<=s->dialogue)return 0;
    s->dialogue=line;invalidate(s,VTH_HOOK);s->hook_due=hook_ready(s)&&s->mode==VTH_AUTO;return 1;
}
static VthTicket begin(VthState *s,VthSource source){
    if(s->next_id==UINT32_MAX)return none(); /* fail closed, never reuse */
    invalidate(s,source);VthTicket t={++s->next_id,source};s->pending[source]=t;s->status[source]=VTH_PENDING;return t;
}
VthTicket vth_ai_manual(VthState *s){return s?begin(s,VTH_AI):none();}
VthTicket vth_hook_take(VthState *s,int manual){
    if(!s||!hook_ready(s)||!s->dialogue||(!manual&&!s->hook_due))return none();
    VthTicket t=begin(s,VTH_HOOK);if(t.id)s->hook_due=0;return t;
}
int vth_cancel(VthState *s,VthTicket t){if(!current(s,t))return 0;invalidate(s,t.source);return 1;}
int vth_finish_error(VthState *s,VthTicket t,VthStatus status){
    if(!current(s,t)||(status!=VTH_MISSING&&status!=VTH_FAILED))return 0;
    invalidate(s,t.source);s->status[t.source]=status;return 1;
}
int vth_ai_clean(VthState *s,VthTicket t,int clean){if(!current(s,t)||t.source!=VTH_AI)return 0;s->clean=!!clean;return 1;}
static int bitmap_ok(VthBitmap b,size_t cap){
    if(b.w<256||b.w>PREF_W_MAX||b.w%8||b.h<96||b.h>PREF_H_MAX||b.font<16||b.font>36||!b.pages||b.pages>VTC_PANEL_PAGES)return 0;
    return b.bytes==(size_t)(b.w/8)*b.h*b.pages&&b.bytes<=cap;
}
int vth_publish(VthState *s,VthTicket t,VthBitmap b,const uint8_t *src,uint8_t *panel,size_t cap){
    if(!current(s,t)||!src||!panel||!bitmap_ok(b,cap))return 0;
    memmove(panel,src,b.bytes);s->bitmap=b;s->shown=t;s->visible=1;s->reflow_id=0;invalidate(s,t.source);s->status[t.source]=VTH_OK;return 1;
}
VthReflow vth_reflow_begin(VthState *s){
    VthReflow r={0,{0,VTH_NONE}};if(!s||!s->visible||s->next_id==UINT32_MAX)return r;
    r.id=++s->next_id;r.result=s->shown;s->reflow_id=r.id;return r;
}
int vth_reflow(VthState *s,VthReflow r,VthBitmap b,const uint8_t *src,uint8_t *panel,size_t cap){
    if(!s||!s->visible||!r.id||r.id!=s->reflow_id||!same(s->shown,r.result)||!src||!panel||!bitmap_ok(b,cap))return 0;
    memmove(panel,src,b.bytes);s->bitmap=b;s->reflow_id=0;return 1;
}
void vth_hide(VthState *s){if(s){s->visible=0;s->shown=none();s->reflow_id=0;memset(&s->bitmap,0,sizeof(s->bitmap));}}
int vth_visible(const VthState *s){return s&&s->visible&&!s->clean;}
