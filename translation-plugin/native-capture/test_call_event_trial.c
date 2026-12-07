#include "call_event_trial.h"
#include <assert.h>
#include <stdio.h>
static VeQueue q;
static VeConsensus c;
static VeSingle single;
int main(void){
    assert(ve_verified_build("PCSG00866",0x0102u,0x2f76aa3cu));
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
    puts("CALL event trial: preserve overwritten text, dedup, two distinct callers, stale/preload isolation, latest queue, contention PASS");
}
