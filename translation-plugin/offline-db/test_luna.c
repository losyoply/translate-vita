#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "index.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void){
    char dir[]="/tmp/vto-luna-XXXXXX";assert(mkdtemp(dir));char src[256],dst[256];
    snprintf(src,sizeof(src),"%s/src.sqlite",dir);snprintf(dst,sizeof(dst),"%s/index.sqlite",dir);
    const char *cases[]={"{\"rengong\":\"\\u4f60\\n\\uD83D\\uDE00\"}","{\"other\":\"x\"}","{\"rengong\":\"x\",\"rengong\":\"y\"}","{\"rengong\":null}","{\"rengong\":\"\\uD800\"}","{\"rengong\":\"x\"}junk","{\"rengong\":\"\"}"};
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);i++){
        sqlite3 *db=0;sqlite3_stmt *s=0;
        assert(sqlite3_open(src,&db)==SQLITE_OK);
        assert(sqlite3_exec(db,"CREATE TABLE artificialtrans(id INTEGER PRIMARY KEY,source TEXT,machineTrans TEXT,origin TEXT)",0,0,0)==SQLITE_OK);
        assert(sqlite3_prepare_v2(db,"INSERT INTO artificialtrans VALUES(1,'test',?1,'test')",-1,&s,0)==SQLITE_OK);
        assert(sqlite3_bind_text(s,1,cases[i],-1,SQLITE_TRANSIENT)==SQLITE_OK&&sqlite3_step(s)==SQLITE_DONE);
        sqlite3_finalize(s);assert(sqlite3_close(db)==SQLITE_OK);
        VtoIndex x={0};assert(vto_create(&x,dst,"PCSG01157")==VTO_EXACT);
        int r=vto_import_luna(&x,src);
        if(i==0){
            assert(r==VTO_EXACT&&vto_finish(&x)==VTO_EXACT);vto_close(&x);
            assert(vto_open(&x,dst,"PCSG01157")==VTO_EXACT);char out[64];size_t n;
            assert(vto_lookup(&x,"test",4,out,sizeof(out),&n)==VTO_EXACT&&!strcmp(out,"你\n😀"));
        }else{assert(r!=VTO_EXACT&&vto_finish(&x)!=VTO_EXACT);}
        vto_close(&x);assert(!unlink(src)&&!unlink(dst));
    }
    assert(!rmdir(dir));puts("Luna adapter: exact Unicode decoding and six malformed/ambiguous inputs rejected PASS");return 0;
}
