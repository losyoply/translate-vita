#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "index.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void add(VtoIndex *x,const char *s,const char *t){assert(vto_add(x,s,strlen(s),t,strlen(t))==VTO_EXACT);}
static void expect(VtoIndex *x,const char *s,int fuzzy,int r,const char *t){char out[VTO_TEXT_MAX+1];size_t n;assert(vto_lookup_match(x,s,strlen(s),out,sizeof(out),&n,fuzzy)==r);if(t)assert(n==strlen(t)&&!strcmp(out,t));else assert(!n&&!out[0]);}
int main(void){char dir[]="/tmp/vto-match-XXXXXX",p[256];assert(mkdtemp(dir));snprintf(p,sizeof(p),"%s/index.sqlite",dir);VtoIndex x={0};assert(vto_create(&x,p,"PCSG01157")==VTO_EXACT);
    add(&x,"　ＡＢＣ！  ","寬字");add(&x,"衝突 Ａ","甲");add(&x,"衝突 A","乙");add(&x,"今日は本当にたのしい日ですね。","今天真開心。");add(&x,"あいうえおかきくけこさしすせそ","甲");add(&x,"あいうえおかぎくけこさしすせそ","乙");
    char key[128];for(unsigned i=0;i<17;i++){snprintf(key,sizeof(key),"多い候補ですあいうえお%02u",i);add(&x,key,"其他");}
    assert(vto_finish(&x)==VTO_EXACT);vto_close(&x);assert(vto_open(&x,p,"PCSG01157")==VTO_EXACT);
    expect(&x,"ABC!",0,VTO_EXACT,"寬字");expect(&x,"衝突 A",0,VTO_EXACT,"乙");expect(&x,"衝突　A ",0,VTO_AMBIGUOUS,0);
    expect(&x,"今日は本当にたのじい日ですね。",0,VTO_MISS,0);expect(&x,"今日は本当にたのじい日ですね。",1,VTO_EXACT,"今天真開心。");
    expect(&x,"あいうえおかしくけこさしすせそ",1,VTO_AMBIGUOUS,0);expect(&x,"今日は本当にたのしい日ですね！",1,VTO_MISS,0);expect(&x,"多い候補ですあいうえお99",1,VTO_AMBIGUOUS,0);
    vto_close(&x);sqlite3 *db=0;assert(sqlite3_open(p,&db)==SQLITE_OK&&sqlite3_exec(db,"DROP TABLE vto_normalized",0,0,0)==SQLITE_OK&&sqlite3_close(db)==SQLITE_OK);
    assert(vto_open(&x,p,"PCSG01157")==VTO_EXACT);expect(&x,"ABC!",1,VTO_MISS,0);expect(&x,"　ＡＢＣ！  ",1,VTO_EXACT,"寬字");vto_close(&x);assert(!unlink(p)&&!rmdir(dir));puts("matching: exact priority, normalized collision, opt-in kana typo, ambiguous/overfull rejection, v1 compatibility PASS");return 0;}
