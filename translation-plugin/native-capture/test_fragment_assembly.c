#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "fragment_assembly.h"
#include "fragment_queue.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static VtfAssembly a;
static VtfQueue q;
static char out[VTO_KEY_MAX+1];
static size_t n;
static int exact(void *ctx,const char *k,size_t kn){char dst[VTO_TEXT_MAX+1];size_t len;return vto_lookup_layout(ctx,k,kn,dst,sizeof(dst),&len,0,0);}
static int prefix(void *ctx,const char *k,size_t kn){return vto_has_prefix(ctx,k,kn);}
static void feed(VtoIndex *x,const char *s,uint64_t us,int want,const char *key){n=strlen(s);memcpy(out,s,n+1);assert(vtf_assemble(&a,out,&n,us,exact,prefix,x)==want);if(key){assert(!strcmp(out,key));assert(n==strlen(key));}}
static void add(VtoIndex *x,const char *k,const char *v){assert(vto_add(x,k,strlen(k),v,strlen(v))==VTO_EXACT);}
int main(int argc,char **argv){
    char dir[]="/tmp/vtf-test-XXXXXX";assert(mkdtemp(dir));char path[256];snprintf(path,sizeof(path),"%s/db.sqlite",dir);
    VtoIndex x={0};assert(vto_create(&x,path,"PCSG01157")==VTO_EXACT);
    add(&x,"春の風が吹いて、花が咲く！","春天");add(&x,"独立した文。","獨立");
    add(&x,"春の風が吹いて、花が咲く！別の文","別文");
    add(&x,"あいうえおかきくけこさしすせそ","長句");add(&x,"空の色！","天空");
    add(&x,"短い％＿文字","符號");add(&x,"曖昧な答え。","甲");add(&x,"曖昧な答え。","乙");
    assert(vto_finish(&x)==VTO_EXACT);vto_close(&x);assert(vto_open(&x,path,"PCSG01157")==VTO_EXACT);
    assert(prefix(&x,"春の風",strlen("春の風"))==VTO_EXACT);
    assert(prefix(&x,"独立した文。",strlen("独立した文。"))==VTO_MISS);
    assert(prefix(&x,"短い％＿",strlen("短い％＿"))==VTO_EXACT);
    assert(prefix(&x,"短い%_",strlen("短い%_"))==VTO_EXACT);
    feed(&x,"春の風が吹いて、",100,VTF_HOLD,0);
    feed(&x,"花が咲く！",2369010,VTF_READY,"春の風が吹いて、花が咲く！");assert(!a.n);
    feed(&x,"春の風",3000000,VTF_HOLD,0);feed(&x,"春の風",3001000,VTF_UNCHANGED,0);
    feed(&x,"が吹いて、",4000000,VTF_HOLD,0);feed(&x,"花が",5000000,VTF_HOLD,0);
    feed(&x,"咲く!",6000000,VTF_READY,"春の風が吹いて、花が咲く!");
    feed(&x,"春の風",7000000,VTF_HOLD,0);feed(&x,"春の風が吹いて、",8000000,VTF_HOLD,0);
    feed(&x,"春の風が吹いて、花が咲く！",9000000,VTF_READY,"春の風が吹いて、花が咲く！");
    feed(&x,"春の風",10000000,VTF_HOLD,0);feed(&x,"独立した文。",10001000,VTF_READY,"独立した文。");assert(!a.n);
    feed(&x,"春の風",11000000,VTF_HOLD,0);assert(vtf_expired(&a,21000000));feed(&x,"花が咲く！",21000000,VTF_READY,"花が咲く！");
    feed(&x,"曖昧な",22000000,VTF_HOLD,0);feed(&x,"答え。",22001000,VTF_READY,"答え。");assert(!a.n);
    const char *longkey="あいうえおかきくけこさしすせそ";
    for(unsigned i=0;i<15;i++){char one[4];memcpy(one,longkey+3*i,3);one[3]=0;feed(&x,one,23000000+i*1000,i==14?VTF_READY:VTF_HOLD,i==14?longkey:0);}
    feed(&x,"空の",24000000,VTF_HOLD,0);feed(&x,"無関係",24001000,VTF_READY,"無関係");assert(!a.n);
    uint8_t bytes[]={1,2,3};VtfEvent ev;
    for(unsigned i=0;i<VTF_QUEUE;i++)vtf_offer(&q,i,bytes,sizeof(bytes),1);
    for(unsigned i=0;i<VTF_QUEUE;i++)assert(vtf_take(&q,&ev)==1&&ev.us==i&&ev.n==sizeof(bytes)&&!memcmp(ev.raw,bytes,ev.n));
    assert(vtf_take(&q,&ev)==0);
    /* Replay observed ordering while worker is busy: valid, empty, valid.
     * The old global flag discarded both captures. The next page survives. */
    vtf_offer(&q,100,bytes,sizeof(bytes),1);vtf_gap(&q);vtf_offer(&q,200,bytes,sizeof(bytes),1);
    assert(vtf_take(&q,&ev)==1&&ev.us==100);assert(vtf_take(&q,&ev)==-1);
    assert(vtf_take(&q,&ev)==1&&ev.us==200);assert(vtf_take(&q,&ev)==0);
    vtf_gap(&q);vtf_gap(&q);vtf_offer(&q,300,bytes,sizeof(bytes),1);vtf_gap(&q);vtf_offer(&q,400,bytes,sizeof(bytes),1);vtf_gap(&q);
    assert(vtf_take(&q,&ev)==-1);assert(vtf_take(&q,&ev)==1&&ev.us==300);
    assert(vtf_take(&q,&ev)==-1);assert(vtf_take(&q,&ev)==1&&ev.us==400);
    assert(vtf_take(&q,&ev)==-1&&vtf_take(&q,&ev)==0);
    /* The worker must not join text across an empty callback, even if
     * the combined text would otherwise exactly match the index. */
    const char *first="春の風が吹いて、",*tail="花が咲く！",*next="独立した文。";
    vtf_offer(&q,500,(const uint8_t*)first,strlen(first),1);vtf_gap(&q);
    vtf_offer(&q,600,(const uint8_t*)tail,strlen(tail),1);vtf_offer(&q,700,(const uint8_t*)next,strlen(next),1);
    assert(vtf_take(&q,&ev)==1);feed(&x,first,ev.us,VTF_HOLD,0);
    assert(vtf_take(&q,&ev)==-1);vtf_clear(&a);
    assert(vtf_take(&q,&ev)==1);feed(&x,tail,ev.us,VTF_READY,tail);assert(exact(&x,out,n)==VTO_MISS);
    assert(vtf_take(&q,&ev)==1);feed(&x,next,ev.us,VTF_READY,next);assert(exact(&x,out,n)==VTO_EXACT);
    assert(vtf_take(&q,&ev)==0);
    /* True overflow may discard the backlog but not the latest event. */
    for(unsigned i=0;i<=VTF_QUEUE;i++)vtf_offer(&q,i,bytes,sizeof(bytes),1);
    assert(vtf_take(&q,&ev)==-1);assert(vtf_take(&q,&ev)==1&&ev.us==VTF_QUEUE);assert(vtf_take(&q,&ev)==0);
    q.lock=1;vtf_offer(&q,0,bytes,sizeof(bytes),1);q.lock=0;assert(vtf_take(&q,&ev)==-1);
    vtf_offer(&q,800,bytes,sizeof(bytes),1);q.lock=1;vtf_offer(&q,801,bytes,sizeof(bytes),1);q.lock=0;
    vtf_offer(&q,802,bytes,sizeof(bytes),1);assert(vtf_take(&q,&ev)==1&&ev.us==800);assert(vtf_take(&q,&ev)==-1);assert(vtf_take(&q,&ev)==1&&ev.us==802);assert(vtf_take(&q,&ev)==0);
    vto_close(&x);assert(!unlink(path)&&!rmdir(dir));
    puts("fragment assembly: 2/4/15 fragments, cumulative/duplicate, normalized, ambiguity, timeout, ordered GAP, next page, overflow and contention PASS");
    if(argc==4){assert(vto_open(&x,argv[1],"PCSG01157")==VTO_EXACT);vtf_clear(&a);feed(&x,argv[2],100,VTF_HOLD,0);feed(&x,argv[3],2369010,VTF_READY,0);assert(exact(&x,out,n)==VTO_EXACT);vto_close(&x);puts("Existing read-only game index: observed 2.368910s split -> exact HIT PASS");}
    return 0;
}
