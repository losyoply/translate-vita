#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "service_worker.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static VtoSession s;
static VtoWorker w;
static VtoRequest a,b;
static VtoReply ra,rb;
static void add(VtoIndex *db,const char *k,const char *v){assert(vto_add(db,k,strlen(k),v,strlen(v))==VTO_EXACT);}
static void line(const char *k){assert(vto_session_dialogue(&s,k,strlen(k))==1);}
static void expect(const char *v){assert(s.available&&s.shown.status==VTO_REPLY_EXACT&&s.shown.length==strlen(v)&&!memcmp(s.shown.text,v,strlen(v)));}
int main(void){
    char dir[]="/tmp/vto-service-XXXXXX";assert(mkdtemp(dir));char p[256],p2[256];
    snprintf(p,sizeof(p),"%s/one.sqlite",dir);snprintf(p2,sizeof(p2),"%s/two.sqlite",dir);
    VtoIndex db={0};assert(vto_create(&db,p,"PCSG01157")==VTO_EXACT);
    add(&db,"ねぇ、待って～！","欸，等等我～！");add(&db,"ありがとう","謝謝");add(&db,"同じ","甲");add(&db,"同じ","乙");
    assert(vto_finish(&db)==VTO_EXACT);vto_close(&db);
    assert(vto_create(&db,p2,"PCSG01157")==VTO_EXACT);add(&db,"ありがとう","多謝");assert(vto_finish(&db)==VTO_EXACT);vto_close(&db);
    assert(vto_worker_bind(&w,p,"PCSG01157",7)==VTO_EXACT);assert(vto_session_begin(&s,7));
    line("ねぇ、待って～！");assert(vto_session_take(&s,&a));assert(vto_worker_query(&w,&a,&ra));
    line("ありがとう");assert(!s.available);assert(!vto_session_accept(&s,&ra));assert(vto_session_take(&s,&b));assert(vto_worker_query(&w,&b,&rb));assert(vto_session_accept(&s,&rb));expect("謝謝");assert(!vto_session_accept(&s,&rb));
    assert(vto_session_dialogue(&s,"ありがとう",strlen("ありがとう"))==0&&!vto_session_take(&s,&a));
    vto_session_pause(&s,1);expect("謝謝");line("ねぇ、待って～！");assert(!s.available&&!vto_session_take(&s,&a));
    ra.sequence=s.sequence;ra.epoch=s.epoch;assert(!vto_session_accept(&s,&ra));
    assert(vto_session_manual(&s)&&vto_session_take(&s,&a)&&vto_worker_query(&w,&a,&ra)&&vto_session_accept(&s,&ra));expect("欸，等等我～！");
    vto_session_pause(&s,0);assert(vto_session_take(&s,&a));assert(vto_worker_query(&w,&a,&ra));assert(vto_session_accept(&s,&ra));expect("欸，等等我～！");vto_session_pause(&s,1);assert(!vto_session_accept(&s,&ra));
    vto_session_pause(&s,0);line("未收錄");assert(vto_session_take(&s,&a)&&vto_worker_query(&w,&a,&ra)&&vto_session_accept(&s,&ra));assert(s.shown.status==VTO_REPLY_MISSING&&!s.shown.length);
    line("同じ");assert(vto_session_take(&s,&a)&&vto_worker_query(&w,&a,&ra)&&vto_session_accept(&s,&ra));assert(s.shown.status==VTO_REPLY_AMBIGUOUS&&!s.shown.length);
    line("ありがとう");assert(vto_session_take(&s,&a)&&vto_worker_query(&w,&a,&ra));
    assert(vto_worker_bind(&w,p2,"PCSG01157",8)==VTO_EXACT);assert(vto_session_begin(&s,8));line("ありがとう");assert(!vto_session_accept(&s,&ra)&&!vto_worker_query(&w,&a,&rb));assert(vto_session_take(&s,&b)&&vto_worker_query(&w,&b,&rb)&&vto_session_accept(&s,&rb));expect("多謝");
    assert(vto_worker_bind(&w,p2,"PCSG00992",9)!=VTO_EXACT);assert(vto_session_begin(&s,9));line("ありがとう");assert(vto_session_take(&s,&a)&&vto_worker_query(&w,&a,&ra)&&vto_session_accept(&s,&ra));assert(s.shown.status==VTO_REPLY_UNAVAILABLE);
    a.length=VTO_SERVICE_KEY+1;assert(!vto_worker_query(&w,&a,&ra));a.length=1;a.key[0]=0;assert(!vto_worker_query(&w,&a,&ra));
    line("新しい");assert(vto_session_take(&s,&a));memset(&ra,0,sizeof(ra));ra.abi=VTO_SERVICE_ABI;ra.epoch=s.epoch;ra.sequence=s.sequence;ra.status=VTO_REPLY_EXACT;ra.length=VTO_SERVICE_TEXT+1;assert(!vto_session_accept(&s,&ra));
    s.sequence=UINT32_MAX;assert(!vto_session_manual(&s)&&!s.enabled);
    vto_session_end(&s);vto_worker_close(&w);assert(!unlink(p)&&!unlink(p2)&&!rmdir(dir));
    printf("offline service: exact/miss/ambiguous, rapid dialogue, stale replies, pause/manual, dataset switch, wrong title, malformed IPC and sequence wrap PASS (%zu B session, %zu B worker)\n",sizeof(s),sizeof(w));return 0;
}
