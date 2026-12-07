#include "hybrid_call_select.h"
#include "../offline-db/match.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static VjoStreamSlot slots[12];
static VjoStreamClock clock;
static const uint32_t base=0x1000u,caller=0x101u;
static void offer(uint32_t key,const char *s){
    assert(vjo_stream_offer_caller(slots,12,&clock,base+key,
        (const uint8_t *)s,(unsigned)strlen(s),0)>=0);
}
int main(void){
    char wrapped[]="【我々の目的はただひとつ。#n  この新宿区を再生の足がかりとし、#n　汚染を浄化していくことにあります】";
    const char *plain="【我々の目的はただひとつ。この新宿区を再生の足がかりとし、汚染を浄化していくことにあります】";
    assert(vto_unwrap(wrapped,strlen(wrapped))==strlen(plain)&&!strcmp(wrapped,plain));
    char unknown[]="星野 #Name[1] #next ##n";
    assert(vto_unwrap(unknown,strlen(unknown))==strlen("星野 #Name[1] #next ##n")&&!strcmp(unknown,"星野 #Name[1] #next ##n"));
    char bare[]="台詞#n次の台詞";
    assert(vto_unwrap(bare,strlen(bare))==strlen("台詞次の台詞")&&!strcmp(bare,"台詞次の台詞"));
    puts("CALL line-break cleanup: observed #n, spaces, unknown commands preserved PASS");
    VtCallLearning learn={0};
    assert(vt_call_new(&learn.slot[0],0x101,1));
    vt_call_prove(&learn.slot[0],11);vt_call_prove(&learn.slot[0],11);
    assert(!vt_call_choose(&learn)&&learn.slot[0].count==1);
    assert(!vt_call_new(&learn.slot[0],0x101,1));
    assert(vt_call_new(&learn.slot[0],0x101,2));vt_call_prove(&learn.slot[0],12);
    assert(!vt_call_choose(&learn));
    assert(vt_call_new(&learn.slot[0],0x101,3));vt_call_prove(&learn.slot[0],13);
    assert(vt_call_new(&learn.slot[1],0x201,4));
    vt_call_prove(&learn.slot[1],21);vt_call_prove(&learn.slot[1],22);vt_call_prove(&learn.slot[1],23);
    assert(!vt_call_choose(&learn)); /* equal evidence: no guessing */
    assert(vt_call_new(&learn.slot[1],0x301,5)&&!learn.slot[1].count);
    assert(vt_call_choose(&learn)==0x101);
    puts("CALL learning: distinct hits, duplicates, ties, replacement PASS");
    VtCallCandidate c[3]={{0x101,10,100,1},{0x201,11,200,1},{0x301,12,300,0}};
    assert(vt_call_pick(c,3,0x101,9)==0);
    assert(vt_call_pick(c,3,0x101,10)==1); /* alternate after primary stalls */
    assert(vt_call_pick(c,3,0x201,11)==-1); /* unqualified menu */
    assert(vt_call_pick(c,3,0,9)==-1); /* conflicting exact texts */
    c[1].hash=100;
    assert(vt_call_pick(c,3,0,9)==1); /* equivalent caller text */
    c[1].seq=1;c[0].seq=UINT32_MAX;
    assert(vt_call_pick(c,3,0x101,UINT32_MAX)==1);
    puts("CALL switching: stalled primary, unqualified alternate, conflicts, equivalent text and wrap PASS");
    for(unsigned i=0;i<12;i++)slots[i].kind=VT_CALL_KIND;
    VjoStreamSnap s={0};
    assert(!vt_call_latest(slots,12,base,caller,0,&s));
    offer(caller,"第一の台詞");
    offer(0x201u,"メニュー");
    assert(vt_call_latest(slots,12,base,caller,0,&s));
    assert(s.n==strlen("第一の台詞")&&!memcmp(s.raw,"第一の台詞",s.n));
    uint32_t seen=s.seq;
    offer(caller,"第一の台詞");
    assert(!vt_call_latest(slots,12,base,caller,seen,&s));
    for(unsigned i=0;i<1000;i++){
        char line[64];snprintf(line,sizeof(line),"台詞 %u",i);offer(caller,line);
        offer(0x201u,"メニュー");
    }
    assert(vt_call_latest(slots,12,base,caller,seen,&s));
    assert(s.n==strlen("台詞 999")&&!memcmp(s.raw,"台詞 999",s.n));
    seen=s.seq;
    assert(vjo_stream_try_lock(&slots[s.id-1]));
    assert(!vt_call_latest(slots,12,base,caller,0,&s));
    vjo_stream_unlock(&slots[s.id-1]);
    assert(!vt_call_latest(slots,12,base,caller,seen,&s));
    __atomic_store_n(&clock.clock,UINT32_MAX-1u,__ATOMIC_RELAXED);
    offer(caller,"前の台詞");
    assert(vt_call_latest(slots,12,base,caller,0,&s)&&s.seq==UINT32_MAX);
    offer(caller,"次の台詞");
    assert(vt_call_latest(slots,12,base,caller,UINT32_MAX,&s)&&s.seq==1);
    assert(!vt_call_latest(slots,12,base,caller,1,&s));
    puts("CALL stream selection: empty, foreign caller, duplicate, 1000 updates, busy slot, sequence wrap PASS");
    return 0;
}
