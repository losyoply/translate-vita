#include "call_event_trial.h"
#include <assert.h>
#include <stdio.h>
static VeQueue q;
static VeConsensus c;
static VeSingle single;
int main(void){
    assert(ve_verified_build("PCSG00866",0x0102u,0x2f76aa3cu));
    assert(ve_verified_build("PCSG00530",0x0100u,0x846f514cu));
    assert(!ve_verified_build("PCSG00530",0x0101u,0x846f514cu));
    assert(!ve_verified_build("PCSG00530",0x0100u,0));
    assert(!ve_verified_build("PCSG00866",0x0101u,0x2f76aa3cu));
    assert(!ve_verified_build("PCSG00866",0x0102u,0));
    assert(!ve_verified_build("PCSG01157",0x0102u,0x2f76aa3cu));
    assert(!ve_verified_build(0,0x0102u,0x2f76aa3cu));
    const char *a="ま、まあそうなんだが……",*b="……何より、あのおばあさんも不安なんじゃないでしょうか",*name="星野 市香";
    const uint32_t x=0xcd381u,y=0xbf757u,z=0x12537u;
    VeEvent e;
    assert(ve_offer(&q,x,100,(const uint8_t*)a,strlen(a)));
    assert(!ve_offer(&q,x,101,(const uint8_t*)a,strlen(a)));
    assert(ve_offer(&q,x,102,(const uint8_t*)name,strlen(name)));
    assert(ve_offer(&q,y,103,(const uint8_t*)a,strlen(a)));
    assert(ve_take(&q,&e)&&e.caller==x&&e.n==strlen(a)&&!memcmp(e.raw,a,e.n));
    assert(ve_take(&q,&e)&&e.n==strlen(name));
    assert(ve_take(&q,&e)&&e.caller==y&&e.n==strlen(a));
    assert(!ve_take(&q,&e));
    assert(!ve_consensus(&c,x,100,a,strlen(a)));
    assert(!ve_consensus(&c,x,101,a,strlen(a)));
    assert(!ve_consensus(&c,z,102,b,strlen(b)));
    assert(ve_consensus(&c,y,103,a,strlen(a)));
    assert(!ve_consensus(&c,x,1000,b,strlen(b)));
    assert(ve_consensus(&c,y,1001,b,strlen(b)));
    assert(!ve_consensus(&c,z,2000,a,strlen(a)));
    assert(ve_offer(&q,x,1000,(const uint8_t*)a,strlen(a)));
    for(unsigned i=0;i<VE_QUEUE;i++)assert(ve_offer(&q,0x2000u+i,1000,(const uint8_t*)b,strlen(b)));
    assert(q.count==VE_QUEUE&&q.drops==1);
    assert(ve_take(&q,&e)&&e.caller==0x2000u);
    assert(ve_lock(&q.lock));assert(!ve_offer(&q,x,2000,(const uint8_t*)a,strlen(a))&&q.drops==2);ve_unlock(&q.lock);
    char out[VE_TEXT];const char *third="四月一日。";
    ve_single_observe(&single,z,100,a,strlen(a));ve_single_observe(&single,z,101,b,strlen(b));ve_single_observe(&single,z,102,third,strlen(third));
    assert(!ve_single_pick(&single,400,out,sizeof(out))); /* preloaded burst */
    ve_single_observe(&single,z,500,b,strlen(b));assert(!ve_single_pick(&single,800,out,sizeof(out)));
    ve_single_observe(&single,z,900,third,strlen(third));assert(!ve_single_pick(&single,1000,out,sizeof(out)));
    assert(ve_single_pick(&single,1150,out,sizeof(out))==strlen(third)&&!strcmp(out,third));
    assert(!ve_single_pick(&single,1200,out,sizeof(out)));
    ve_single_observe(&single,z,1300,a,strlen(a));ve_single_pair(&single,1310);
    assert(!ve_single_pick(&single,1600,out,sizeof(out))); /* paired evidence wins */
    ve_single_observe(&single,z,3000,b,strlen(b));assert(ve_single_pick(&single,3250,out,sizeof(out))==strlen(b)&&!strcmp(out,b));
    ve_single_observe(&single,x,4000,a,strlen(a));ve_single_observe(&single,x,4400,b,strlen(b));ve_single_observe(&single,x,4800,third,strlen(third));
    ve_single_observe(&single,z,4800,a,strlen(a));assert(!ve_single_pick(&single,5100,out,sizeof(out))); /* conflict */
    assert(!ve_single_pick(&single,5600,out,sizeof(out))); /* expired */
    memset(&q,0,sizeof(q));
    assert(ve_offer(&q,x,6000,(const uint8_t*)a,strlen(a)));
    for(unsigned i=0;i<VE_WEAK_MAX;i++)assert(ve_offer_ex(&q,0x3000u+i,6000,(const uint8_t*)"?",1,2,i+2));
    assert(!ve_offer_ex(&q,x,6000,(const uint8_t*)"!",1,2,99)&&q.count==VE_WEAK_MAX+1u);
    assert(ve_take(&q,&e)&&!e.weak&&e.caller==x);
    assert(ve_take(&q,&e)&&e.weak==2&&e.seq==2&&q.weak_count==VE_WEAK_MAX-1u);
    assert(ve_short_fresh(&e,e.caller,1,6010));assert(!ve_short_fresh(&e,e.caller,2,6010));
    assert(!ve_short_fresh(&e,x,1,6010)&&!ve_short_fresh(&e,e.caller,1,6800));
    memset(&single,0,sizeof(single));
    const char *punct="……";
    assert(!ve_single_observe_ex(&single,x,100,punct,strlen(punct),0));
    ve_single_observe(&single,x,100,a,strlen(a));
    assert(!ve_single_observe_ex(&single,x,500,punct,strlen(punct),0));
    ve_single_observe(&single,x,500,b,strlen(b));ve_single_observe(&single,x,900,third,strlen(third));
    assert(ve_single_pick(&single,1150,out,sizeof(out))==strlen(third));
    assert(ve_single_observe_ex(&single,x,1300,punct,strlen(punct),0));
    assert(ve_single_pick(&single,1550,out,sizeof(out))==strlen(punct)&&!strcmp(out,punct));
    puts("CALL event trial: preserve overwritten text, dedup, two distinct callers, stale/preload isolation, latest queue, contention PASS");
}
