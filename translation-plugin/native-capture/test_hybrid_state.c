#include "hybrid_state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CAP (PREF_PAGE_BYTES*VTC_PANEL_PAGES)
static uint8_t panel[CAP],a[CAP],h[CAP],snapshot[CAP];
static const VthBitmap bmp={256,96,26,1,3072};
static const VthBitmap resized={320,120,24,2,9600};
static VthState s;
static void fresh(void){vth_init(&s);memset(panel,0,CAP);assert(vth_configure(&s,VTH_AUTO,1,1,1));}
static void shown(VthTicket t,unsigned char c){assert(s.visible&&s.shown.id==t.id&&s.shown.source==t.source);assert(panel[0]==c&&panel[s.bitmap.bytes-1]==c);}
static int publish(VthTicket t){return vth_publish(&s,t,bmp,t.source==VTH_AI?a:h,panel,CAP);}
static VthTicket line(unsigned n){assert(vth_dialogue(&s,n));VthTicket t=vth_hook_take(&s,0);assert(t.id&&t.source==VTH_HOOK);return t;}
static void test_completion_order(void){
    fresh();VthTicket ai=vth_ai_manual(&s),hook=line(1);assert(ai.id<hook.id);
    assert(publish(hook));shown(hook,0x55);assert(publish(ai));shown(ai,0xaa); /* older request completed later */
    assert(!publish(hook)&&!publish(ai));shown(ai,0xaa);
    hook=line(2);assert(publish(hook));shown(hook,0x55);
    fresh();hook=line(1);ai=vth_ai_manual(&s);assert(publish(ai));assert(publish(hook));shown(hook,0x55);
}
static void test_stale_and_errors(void){
    fresh();VthTicket old=line(1),newer=line(2),ai=vth_ai_manual(&s);
    assert(!publish(old));assert(publish(newer));shown(newer,0x55);
    assert(vth_finish_error(&s,ai,VTH_FAILED));assert(!publish(ai));shown(newer,0x55);
    VthTicket miss=line(3);assert(vth_finish_error(&s,miss,VTH_MISSING));shown(newer,0x55);assert(!s.pending[VTH_AI].id);
    ai=vth_ai_manual(&s);assert(vth_cancel(&s,ai));assert(!publish(ai));shown(newer,0x55);
    ai=vth_ai_manual(&s);VthTicket ai2=vth_ai_manual(&s);assert(!publish(ai)&&publish(ai2));shown(ai2,0xaa);
    old=line(4);assert(vth_configure(&s,VTH_AUTO,1,1,2));assert(!publish(old));shown(ai2,0xaa);
    newer=vth_hook_take(&s,0);assert(newer.id&&publish(newer));shown(newer,0x55);
    assert(vth_configure(&s,VTH_AUTO,1,1,3));assert(!s.visible);assert(!publish(newer));
}
static void test_modes(void){
    assert(vth_default_mode(-1,1,1)==VTH_AUTO);assert(vth_default_mode(-1,0,1)==VTH_OFF);assert(vth_default_mode(-1,1,0)==VTH_OFF);assert(vth_default_mode(VTH_OFF,1,1)==VTH_OFF);assert(vth_default_mode(VTH_MANUAL,0,0)==VTH_MANUAL);
    fresh();VthTicket old=line(1);assert(vth_configure(&s,VTH_MANUAL,1,1,1));assert(!publish(old));assert(vth_dialogue(&s,2));assert(!vth_dialogue(&s,2));assert(!vth_dialogue(&s,1));assert(!vth_hook_take(&s,0).id);
    VthTicket t=vth_hook_take(&s,1);assert(t.id&&publish(t));shown(t,0x55);
    assert(vth_configure(&s,VTH_PAUSED,1,1,1));assert(vth_dialogue(&s,3));assert(!vth_hook_take(&s,0).id&&!vth_hook_take(&s,1).id);shown(t,0x55);
    assert(vth_configure(&s,VTH_AUTO,1,1,1));t=vth_hook_take(&s,0);assert(t.id&&publish(t));
    VthTicket ai=vth_ai_manual(&s);assert(vth_configure(&s,VTH_OFF,1,1,1));assert(!s.visible&&!vth_dialogue(&s,4)&&!vth_hook_take(&s,1).id);assert(publish(ai));shown(ai,0xaa);
    assert(vth_configure(&s,VTH_OFF,1,1,2));assert(!vth_hook_take(&s,0).id);shown(ai,0xaa);
    assert(vth_configure(&s,VTH_AUTO,0,1,2));assert(!vth_dialogue(&s,5)&&!vth_hook_take(&s,1).id);
    assert(vth_configure(&s,VTH_AUTO,1,0,0));assert(vth_dialogue(&s,5)&&!vth_hook_take(&s,1).id);
    assert(!vth_configure(&s,VTH_AUTO,1,1,0));assert(vth_configure(&s,VTH_AUTO,1,1,3));assert(vth_hook_take(&s,0).id);assert(!s.pending[VTH_AI].id);
}
static void test_capture_and_reflow(void){
    fresh();VthTicket hook=line(1),ai=vth_ai_manual(&s);assert(publish(hook));assert(vth_ai_clean(&s,ai,1)&&!vth_visible(&s));
    hook=line(2);assert(publish(hook)&&!vth_visible(&s));assert(vth_ai_clean(&s,ai,0)&&vth_visible(&s));shown(hook,0x55);
    VthReflow r=vth_reflow_begin(&s),r2=vth_reflow_begin(&s);assert(r.id&&r2.id>r.id);assert(!vth_reflow(&s,r,resized,h,panel,CAP));assert(vth_reflow(&s,r2,resized,h,panel,CAP));assert(!vth_reflow(&s,r2,resized,h,panel,CAP));shown(hook,0x55);
    r=vth_reflow_begin(&s);assert(publish(ai));assert(!vth_reflow(&s,r,resized,h,panel,CAP));shown(ai,0xaa);
    r=vth_reflow_begin(&s);vth_hide(&s);assert(!vth_visible(&s)&&!vth_reflow(&s,r,resized,a,panel,CAP));assert(!vth_reflow_begin(&s).id);
    ai=vth_ai_manual(&s);assert(vth_ai_clean(&s,ai,1));assert(vth_cancel(&s,ai)&&!s.clean);assert(!vth_ai_clean(&s,ai,1));
}
static void test_bounds(void){
    fresh();VthTicket ai=vth_ai_manual(&s);memcpy(snapshot,panel,CAP);
    VthBitmap bad=bmp;bad.w=257;assert(!vth_publish(&s,ai,bad,a,panel,CAP));bad=bmp;bad.pages=5;assert(!vth_publish(&s,ai,bad,a,panel,CAP));bad=bmp;bad.bytes--;assert(!vth_publish(&s,ai,bad,a,panel,CAP));bad=bmp;bad.h=UINT32_MAX;assert(!vth_publish(&s,ai,bad,a,panel,CAP));assert(!vth_publish(&s,ai,bmp,a,panel,bmp.bytes-1));assert(!vth_publish(&s,ai,bmp,0,panel,CAP));assert(!vth_publish(&s,(VthTicket){ai.id,(VthSource)99},bmp,a,panel,CAP));assert(!memcmp(snapshot,panel,CAP)&&!s.visible);
    assert(publish(ai));shown(ai,0xaa);s.next_id=UINT32_MAX;assert(!vth_ai_manual(&s).id&&!vth_reflow_begin(&s).id);shown(ai,0xaa);
}
int main(void){memset(a,0xaa,CAP);memset(h,0x55,CAP);test_completion_order();test_stale_and_errors();test_modes();test_capture_and_reflow();test_bounds();puts("hybrid: both completion orders, stale/cancel/error/miss, modes/pack, clean capture, reflow, bitmap bounds PASS");return 0;}
