#include "hybrid_skip.h"
#include "hybrid_state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static VthState s;
static uint8_t pixels[3072],panel[3072];
static const VthBitmap b={256,96,26,1,sizeof(pixels)};
int main(void){
    VthSkipGate g={0};uint64_t now=0;vth_init(&s);assert(vth_configure(&s,VTH_AUTO,1,1,1));
    assert(!vth_skip_ready(&g,now,0)&&!vth_skip_ready(&g,now,1));
    VthTicket ai=vth_ai_manual(&s);
    /* 100,000 distinct lines, 1ms apart: no queued requests, no auto AI. */
    for(uint32_t i=1;i<=100000;i++){now+=1000;assert(vth_dialogue(&s,i));vth_skip_changed(&g,now);assert(!vth_skip_ready(&g,now,0));assert(s.hook_due&&!s.pending[VTH_HOOK].id&&s.pending[VTH_AI].id==ai.id);}
    assert(!vth_skip_ready(&g,now+VTH_QUIET_US-1,0));assert(vth_skip_ready(&g,now+VTH_QUIET_US,0));
    assert(vth_skip_remaining(&g,now)==VTH_QUIET_US&&vth_skip_remaining(&g,now+30000)==60000);
    assert(vth_skip_remaining(&g,now+VTH_QUIET_US-1)==1&&vth_skip_remaining(&g,now+VTH_QUIET_US)==0);
    assert(vth_skip_remaining(&g,now-1)==VTH_QUIET_US);
    VthTicket old=vth_hook_take(&s,0);assert(old.id&&s.dialogue==100000);assert(!vth_hook_take(&s,0).id);
    /* A new line during DB I/O invalidates its old result. */
    now+=VTH_QUIET_US+1000;assert(vth_dialogue(&s,100001));vth_skip_changed(&g,now);assert(!vth_publish(&s,old,b,pixels,panel,sizeof(panel)));
    assert(vth_skip_ready(&g,now,1));VthTicket manual=vth_hook_take(&s,1);assert(manual.id&&vth_publish(&s,manual,b,pixels,panel,sizeof(panel)));assert(vth_publish(&s,ai,b,pixels,panel,sizeof(panel))&&s.shown.source==VTH_AI);
    assert(!vth_skip_ready(&g,now-1,0));assert(!vth_skip_ready(&g,now+VTH_QUIET_US-2,0));assert(vth_skip_ready(&g,now+VTH_QUIET_US-1,0));
    assert(vth_configure(&s,VTH_PAUSED,1,1,1));assert(vth_dialogue(&s,100002));vth_skip_changed(&g,now);assert(!vth_hook_take(&s,1).id&&!s.pending[VTH_AI].id);
    puts("skip: 100000 rapid lines coalesced, final line eligible, stale completion rejected, manual bypass, clock reset, pause and AI independence PASS");return 0;
}
