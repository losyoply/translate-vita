#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "index.h"
#include "match.h"
#include "fuzzy_policy.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void add(VtoIndex *x,const char *s,const char *t){assert(vto_add(x,s,strlen(s),t,strlen(t))==VTO_EXACT);}
static void expect(VtoIndex *x,const char *s,int fuzzy,int r,const char *t){char out[VTO_TEXT_MAX+1];size_t n;assert(vto_lookup_match(x,s,strlen(s),out,sizeof(out),&n,fuzzy)==r);if(t)assert(n==strlen(t)&&!strcmp(out,t));else assert(!n&&!out[0]);}
typedef struct {unsigned calls,after;} CancelProbe;
static int cancel_after(void *ctx){CancelProbe *p=ctx;return ++p->calls>=p->after;}
static void expect_cancel(VtoIndex *x,const char *s,unsigned after){
    char out[VTO_TEXT_MAX+1]="stale";size_t n=5;CancelProbe p={0,after};
    assert(vto_lookup_match_cancel(x,s,strlen(s),out,sizeof(out),&n,90,cancel_after,&p)==VTO_CANCELLED);
    assert(p.calls>=after&&!n&&!out[0]);
}
/* Independent, unbanded reference for exhaustive small cases. */
static unsigned ref_edit(const uint32_t *a,unsigned an,const uint32_t *b,unsigned bn){unsigned r[9][9];for(unsigned i=0;i<=an;i++)r[i][0]=i;for(unsigned j=0;j<=bn;j++)r[0][j]=j;for(unsigned i=1;i<=an;i++)for(unsigned j=1;j<=bn;j++)r[i][j]=vto_min(vto_min(r[i-1][j]+1,r[i][j-1]+1),r[i-1][j-1]+(a[i-1]!=b[j-1]));return r[an][bn];}
static void metric_test(void){uint32_t a[8],b[8],seed=7;for(unsigned k=0;k<20000;k++){unsigned an=k%9,bn=(k/9)%9;for(unsigned i=0;i<an;i++){seed=seed*1664525u+1013904223u;a[i]=0x3042+(seed>>28)%4;}for(unsigned i=0;i<bn;i++){seed=seed*1664525u+1013904223u;b[i]=0x3042+(seed>>28)%4;}unsigned d=ref_edit(a,an,b,bn);for(unsigned cut=0;cut<=8;cut++){uint32_t budget=1000;unsigned got=vto_edit(a,an,b,bn,cut,&budget);assert(d<=cut?got==d:got>cut);}}uint32_t budget=0;a[0]=1;b[0]=2;assert(vto_edit(a,1,b,1,1,&budget)==UINT32_MAX);}
/* Compare the optimized path with the original banded implementation at
 * every cutoff, including 32-bit word boundary, repeated and colliding
 * Unicode characters, empty candidates, and long candidate strings. */
static void fast_metric_test(void){
    uint32_t a[64],b[100],seed=19;
    for(unsigned k=0;k<12000;k++){
        unsigned an=1+k%64,bn=(k/64)%101;
        for(unsigned i=0;i<an;i++){seed=seed*1664525u+1013904223u;a[i]=0x3042+(seed>>24)%((k&1)?4:200);}
        for(unsigned i=0;i<bn;i++){seed=seed*1664525u+1013904223u;b[i]=(i<an&&(seed&3))?a[i]:0x3042+(seed>>24)%200;}
        if(!(k%13))for(unsigned i=0;i<bn;i++)b[i]=0x1f600+(i%3);
        uint32_t budget=100000;unsigned d=vto_edit(a,an,b,bn,vto_max(an,bn),&budget);
        assert(d!=UINT32_MAX);
        uint16_t h[VTO_FREQ_BUCKETS];vto_freq_init(h,a,an);VtoWordPattern p;vto_word_init(&p,a,an);
        for(unsigned cut=0;cut<=vto_max(an,bn);cut++){
            if(d<=cut)assert(vto_freq_possible(h,an,b,bn,cut));
            if(p.n){budget=1000;unsigned got=vto_word_edit(&p,b,bn,cut,&budget);assert(d<=cut?got==d:got>cut);}
        }
    }
    uint32_t q[]={0x3042,0x3042,0x1f600},c[]={0x3042,0x1f600,0x3042};
    VtoWordPattern p;vto_word_init(&p,q,3);uint32_t budget=2;assert(vto_word_edit(&p,c,3,2,&budget)==UINT32_MAX);
}
int main(void){char dir[]="/tmp/vto-match-XXXXXX",p[256];assert(mkdtemp(dir));snprintf(p,sizeof(p),"%s/index.sqlite",dir);VtoIndex x={0};assert(vto_create(&x,p,"PCSG01157")==VTO_EXACT);
    metric_test();fast_metric_test();
    assert(vto_fuzzy_step(0,1)==85&&vto_fuzzy_step(1,-1)==80&&vto_fuzzy_step(50,-1)==0&&vto_fuzzy_step(95,1)==100&&vto_fuzzy_step(100,1)==0&&vto_fuzzy_step(0,-1)==100);
    add(&x,"　ＡＢＣ！  ","寬字");add(&x,"衝突 Ａ","甲");add(&x,"衝突 A","乙");add(&x,"今日は本当にたのしい日ですね。","今天真開心。");add(&x,"あいうえおかきくけこさしすせそ","甲");add(&x,"あいうえおかぎくけこさしすせそ","乙");
    add(&x,"「おはようございます」","早安");add(&x,"「今日はとてもいい天気ですね」","天氣很好");
    add(&x,"今度は一緒に買い物へ行こう。","一起購物");add(&x,"今度は一緒に買い物へ行こう！","一起購物");
    add(&x,"未来の約束を忘れないでください。","甲");add(&x,"未来の約束を忘れないでください。","乙");
    add(&x,"でも、今の新宿の状態じゃ事件が起きない保証はないです","用語測試");
    add(&x,"政府が新宿隔離措置を強行してから、新宿署には新宿区民専用窓口が設けられた。","旁白測試");
    add(&x,"#Color[10]文字#Color[7]","保留原樣");add(&x,"文字","純文字");
    char key[128];for(unsigned i=0;i<17;i++){snprintf(key,sizeof(key),"多い候補ですあいうえお%02u",i);add(&x,key,i==0?"其他一":"其他二");}
    assert(vto_finish(&x)==VTO_EXACT);vto_close(&x);assert(vto_open(&x,p,"PCSG01157")==VTO_EXACT);
    expect(&x,"ABC!",0,VTO_EXACT,"寬字");expect(&x,"衝突 A",0,VTO_EXACT,"乙");expect(&x,"衝突　A ",0,VTO_AMBIGUOUS,0);
    expect(&x,"今日は本当にたのじい日ですね。",0,VTO_MISS,0);expect(&x,"今日は本当にたのじい日ですね。",1,VTO_EXACT,"今天真開心。");
    expect(&x,"あいうえおかしくけこさしすせそ",1,VTO_AMBIGUOUS,0);expect(&x,"今日は本当にたのしい日ですね！",1,VTO_EXACT,"今天真開心。");expect(&x,"多い候補ですあいうえお0",1,VTO_AMBIGUOUS,0);
    expect(&x,"おはようございます",85,VTO_MISS,0);expect(&x,"おはようございます",82,VTO_MISS,0);expect(&x,"おはようございます",80,VTO_EXACT,"早安");expect(&x,"おはようございます",79,VTO_EXACT,"早安");
    expect(&x,"「今日はとても\nいい天気ですね」",90,VTO_EXACT,"天氣很好");expect(&x,"「今日はとても\nいい天気ですね」",100,VTO_EXACT,"天氣很好");
    expect(&x,"「今日はとても#n　いい天気ですね」",0,VTO_EXACT,"天氣很好");
    expect(&x,"「今日は とても　いい天気ですね」",0,VTO_EXACT,"天氣很好");
    expect(&x,"「今日はとても#Name[1]いい天気ですね」",0,VTO_MISS,0);
    expect(&x,"でも、今の#Color[10]新宿#Color[7]の状態じゃ#n事件が起きない保証はないです",0,VTO_EXACT,"用語測試");
    expect(&x,"政府が新宿隔離措置を強行してから、#n#Color[10]新宿署#Color[7]には新宿区民専用窓口が設けられた。",0,VTO_EXACT,"旁白測試");
    expect(&x,"#Color[10]文字#Color[7]",0,VTO_EXACT,"保留原樣");
    expect(&x,"##Color[10]文字#Color[7]",0,VTO_MISS,0);
    expect(&x,"#Color[11]文字#Color[7]",0,VTO_MISS,0);
    expect(&x,"#Color[10文字",0,VTO_MISS,0);
    char tagged[]="でも、今の#Color[10]新宿#Color[7]の状態じゃ#n事件が起きない保証はないです",translated[64];size_t tn=0,rn=0;
    assert(vto_lookup_layout(&x,tagged,strlen(tagged),translated,sizeof(translated),&tn,tagged,&rn)==VTO_EXACT);
    assert(rn==strlen("でも、今の新宿の状態じゃ事件が起きない保証はないです")&&!strcmp(tagged,"でも、今の新宿の状態じゃ事件が起きない保証はないです"));
    expect(&x,"今度は一緒に買い物へ行こう？",90,VTO_EXACT,"一起購物");expect(&x,"未来の約束を忘れないでください！",90,VTO_AMBIGUOUS,0);
    /* Exact lookup bypasses the fuzzy cancellation callback. Cancel a
     * queued and a running fuzzy query, then reuse the same statements. */
    CancelProbe cancelled={0,1};char cancel_out[VTO_TEXT_MAX+1];size_t cancel_n=0;
    const char *exact_key="今度は一緒に買い物へ行こう。";
    assert(vto_lookup_match_cancel(&x,exact_key,strlen(exact_key),cancel_out,sizeof(cancel_out),&cancel_n,90,cancel_after,&cancelled)==VTO_EXACT&&!cancelled.calls);
    expect_cancel(&x,"今日は本当にたのじい日ですね。",1);
    expect_cancel(&x,"今日は本当にたのじい日ですね。",2);
    expect(&x,"今日は本当にたのじい日ですね。",90,VTO_EXACT,"今天真開心。");
    vto_close(&x);sqlite3 *db=0;assert(sqlite3_open(p,&db)==SQLITE_OK&&sqlite3_exec(db,"DROP INDEX IF EXISTS vto_fuzzy_len_v1",0,0,0)==SQLITE_OK&&sqlite3_close(db)==SQLITE_OK);
    /* Legacy packs can exceed the candidate limit in total rows. Rows whose
     * lengths cannot meet the threshold must not count as candidates. */
    assert(sqlite3_open(p,&db)==SQLITE_OK&&sqlite3_exec(db,"WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n WHERE i<64098) INSERT INTO vto_normalized SELECT printf('long synthetic unrelated source key %06d',i),'other',0 FROM n",0,0,0)==SQLITE_OK&&sqlite3_close(db)==SQLITE_OK);
    assert(vto_open(&x,p,"PCSG01157")==VTO_EXACT&&!x.fuzzy_indexed);expect(&x,"おはようございます",79,VTO_EXACT,"早安");expect(&x,"今度は一緒に買い物へ行こう？",90,VTO_EXACT,"一起購物");
    /* The SQLite progress handler also interrupts a legacy scan which
     * has no length-compatible rows. It must not poison the next query. */
    expect_cancel(&x,"XYZ",2);expect(&x,"XYZ",90,VTO_MISS,0);
    expect(&x,"今度は一緒に買い物へ行こう？",90,VTO_EXACT,"一起購物");vto_close(&x);
    assert(sqlite3_open(p,&db)==SQLITE_OK&&sqlite3_exec(db,"DROP TABLE vto_normalized",0,0,0)==SQLITE_OK&&sqlite3_close(db)==SQLITE_OK);
    assert(vto_open(&x,p,"PCSG01157")==VTO_EXACT);expect(&x,"ABC!",1,VTO_MISS,0);expect(&x,"　ＡＢＣ！  ",1,VTO_EXACT,"寬字");vto_close(&x);assert(!unlink(p)&&!rmdir(dir));puts("matching: reference metric, exact priority, Unicode edit distance, threshold, ties, legacy compatibility PASS");return 0;}
