#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "index.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static const char title[]="PCSG01157";
static void write_file(const char *p,const char *s){FILE *f=fopen(p,"wb");assert(f);assert(fwrite(s,1,strlen(s),f)==strlen(s));assert(!fclose(f));}
static void expect(VtoIndex *x,const char *k,int want,const char *v){
    char out[VTO_TEXT_MAX+1];size_t n=0;int r=vto_lookup(x,k,strlen(k),out,sizeof(out),&n);
    assert(r==want);if(v){assert(n==strlen(v));assert(!strcmp(out,v));}else assert(!n&&!out[0]);
}
static double now(void){struct timespec ts;assert(!clock_gettime(CLOCK_MONOTONIC,&ts));return ts.tv_sec+ts.tv_nsec*1e-9;}
static int cmp_double(const void *a,const void *b){double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);}
int main(void){
    char dir[]="/tmp/vto-index-XXXXXX";assert(mkdtemp(dir));
    char json[256],src[256],idx[256],idx2[256],bad[256],bulk[256];
    snprintf(json,sizeof(json),"%s/in.json",dir);snprintf(src,sizeof(src),"%s/in.sqlite",dir);
    snprintf(idx,sizeof(idx),"%s/one.sqlite",dir);snprintf(idx2,sizeof(idx2),"%s/two.sqlite",dir);
    snprintf(bad,sizeof(bad),"%s/bad.sqlite",dir);snprintf(bulk,sizeof(bulk),"%s/bulk.sqlite",dir);
    /* Only the first Japanese line is a hardware-observed test key. All
     * translations below are synthetic test fixtures, not a downloaded pack. */
    const char *fixture="\xef\xbb\xbf{\"ねぇ、待って～！\":\"欸，等等我～！\",\"繁簡\":\"繁體与简体\",\"escape\":\"行\\n\\u4f60\\uD83D\\uDE00\",\"同じ\":\"一\",\"同じ\":\"一\",\"競合\":\"甲\",\"競合\":\"乙\"}";
    write_file(json,fixture);
    VtoIndex x={0};assert(vto_create(&x,idx,title)==VTO_EXACT);
    assert(vto_import_json(&x,json)==VTO_EXACT);assert(x.rows==7);assert(vto_finish(&x)==VTO_EXACT);vto_close(&x);
    FILE *f=fopen(json,"rb");assert(f);char orig[512]={0};assert(fread(orig,1,sizeof(orig),f)==strlen(fixture));assert(!fclose(f));assert(!strcmp(orig,fixture));
    assert(vto_create(&x,idx,title)==VTO_EXISTS);
    assert(vto_open(&x,idx,"PCSG00992")!=VTO_EXACT);
    assert(vto_open(&x,idx,title)==VTO_EXACT);
    expect(&x,"ねぇ、待って～！",VTO_EXACT,"欸，等等我～！");
    expect(&x,"繁簡",VTO_EXACT,"繁體与简体");expect(&x,"escape",VTO_EXACT,"行\n你😀");
    expect(&x,"同じ",VTO_EXACT,"一");expect(&x,"競合",VTO_AMBIGUOUS,NULL);
    expect(&x,"ねぇ、待って～！ ",VTO_MISS,NULL);expect(&x,"未知",VTO_MISS,NULL);
    char small[3]="xx";size_t n=3;assert(vto_lookup(&x,"同じ",strlen("同じ"),small,sizeof(small),&n)==VTO_LIMIT&&!n&&!small[0]);
    const char nul[]={ 'a',0,'b' };assert(vto_lookup(&x,nul,sizeof(nul),small,sizeof(small),&n)==VTO_INVALID);
    vto_close(&x);
    const char *invalid[]={"{}","{\"a\":\"b\",}","{\"a\":\"b\"}garbage","{\"a\":\"\\uD800\"}","{\"a\":\"\\uDC00\"}","{\"a\":\"\\u0000\"}","{\"a\":\"\xc0\x80\"}","{\"a\":null}","{\"a\":\"b\",\"x\":\""};
    for(unsigned i=0;i<sizeof(invalid)/sizeof(*invalid);i++){
        write_file(json,invalid[i]);assert(vto_create(&x,bad,title)==VTO_EXACT);assert(vto_import_json(&x,json)!=VTO_EXACT);
        assert(vto_finish(&x)!=VTO_EXACT);vto_close(&x);assert(vto_open(&x,bad,title)!=VTO_EXACT);assert(!unlink(bad));
    }
    sqlite3 *s=0;assert(sqlite3_open(src,&s)==SQLITE_OK);
    assert(sqlite3_exec(s,"CREATE TABLE lines(original TEXT,translated TEXT);INSERT INTO lines VALUES('原文','中文'),('原文','中文'),('衝突','甲'),('衝突','乙');CREATE VIEW fake AS SELECT * FROM lines;",0,0,0)==SQLITE_OK);assert(sqlite3_close(s)==SQLITE_OK);
    assert(vto_create(&x,idx2,title)==VTO_EXACT);assert(vto_import_sqlite(&x,src,"lines","original","translated")==VTO_EXACT);assert(vto_finish(&x)==VTO_EXACT);vto_close(&x);
    assert(vto_open(&x,idx2,title)==VTO_EXACT);expect(&x,"原文",VTO_EXACT,"中文");expect(&x,"衝突",VTO_AMBIGUOUS,NULL);vto_close(&x);
    const char *tables[]={"fake","lines","lines;DROP"};const char *keys[]={"original","missing","original"};
    for(unsigned i=0;i<3;i++){assert(vto_create(&x,bad,title)==VTO_EXACT);assert(vto_import_sqlite(&x,src,tables[i],keys[i],"translated")!=VTO_EXACT);assert(vto_finish(&x)!=VTO_EXACT);vto_close(&x);assert(!unlink(bad));}
    assert(sqlite3_open_v2(src,&s,SQLITE_OPEN_READONLY,0)==SQLITE_OK);sqlite3_stmt *q=0;assert(sqlite3_prepare_v2(s,"SELECT count(*) FROM lines",-1,&q,0)==SQLITE_OK);assert(sqlite3_step(q)==SQLITE_ROW&&sqlite3_column_int(q,0)==4);sqlite3_finalize(q);sqlite3_close(s);
    assert(vto_create(&x,bulk,title)==VTO_EXACT);double start=now();
    char k[128],v[128];for(unsigned i=0;i<100000;i++){int kn=snprintf(k,sizeof(k),"テスト台詞%06u",i),vn=snprintf(v,sizeof(v),"模擬譯文%06u",i);assert(vto_add(&x,k,kn,v,vn)==VTO_EXACT);}
    assert(vto_finish(&x)==VTO_EXACT);vto_close(&x);double import_s=now()-start;
    assert(vto_open(&x,bulk,title)==VTO_EXACT);
    double latency[2000];for(unsigned i=0;i<2000;i++){unsigned id=(i*7919u)%100000u;snprintf(k,sizeof(k),"テスト台詞%06u",id);snprintf(v,sizeof(v),"模擬譯文%06u",id);double t=now();expect(&x,k,VTO_EXACT,v);latency[i]=(now()-t)*1000;}
    qsort(latency,2000,sizeof(double),cmp_double);
    assert(sqlite3_prepare_v2(x.db,"EXPLAIN QUERY PLAN SELECT dst,ambiguous FROM vto_lines WHERE src=?1 COLLATE BINARY",-1,&q,0)==SQLITE_OK);
    assert(sqlite3_step(q)==SQLITE_ROW);const char *plan=(const char*)sqlite3_column_text(q,3);assert(plan&&strstr(plan,"SEARCH")&&strstr(plan,"INDEX"));printf("query_plan: %s\n",plan);sqlite3_finalize(q);vto_close(&x);
    struct stat st;assert(!stat(bulk,&st));printf("100000 rows / import %.3f s / index %lld bytes / 2000 exact checks / p95 %.4f ms (host only)\n",import_s,(long long)st.st_size,latency[1899]);
    assert(!unlink(json)&&!unlink(src)&&!unlink(idx)&&!unlink(idx2)&&!unlink(bulk)&&!rmdir(dir));
    puts("offline-db: JSON/SQLite read-only import, exact/ambiguous/missing, title binding, rollback, Unicode, disk index PASS");return 0;
}
