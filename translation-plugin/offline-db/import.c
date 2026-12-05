/* GPL-3.0. Streaming import. Each JSON string or SQL row is bounded, no
 * whole-file DOM; input is never written or deleted. Import is atomic at
 * the index transaction level and a parse failure poisons the transaction. */
#include "index.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#define VTO_FILE_MAX (512ull*1024*1024)
static int source_ok(const char *p){
    struct stat st;
    return p&&*p&&!stat(p,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&(uint64_t)st.st_size<=VTO_FILE_MAX;
}
static int fail(VtoIndex *x,int r){if(x&&x->writing==1)x->writing=2;return r;}
typedef struct {FILE *file;const unsigned char *data;size_t len,pos;} JsonReader;
static int next(JsonReader *r){return r->file?fgetc(r->file):r->pos<r->len?r->data[r->pos++]:EOF;}
static int nonws(JsonReader *r){int c;do{c=next(r);}while(c==' '||c=='\t'||c=='\r'||c=='\n');return c;}
static int hex4(JsonReader *f){
    int v=0;for(unsigned i=0;i<4;i++){
        int c=next(f),d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
        if(d<0)return -1;
        v=(v<<4)|d;
    }return v;
}
static int push(char *s,size_t *n,size_t cap,unsigned c){
    if(!c||*n>=cap)return 0;
    s[(*n)++]=(char)c;return 1;
}
static int codepoint(char *s,size_t *n,size_t cap,unsigned c){
    if(!c||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return 0;
    if(c<0x80)return push(s,n,cap,c);
    if(c<0x800)return push(s,n,cap,0xc0|(c>>6))&&push(s,n,cap,0x80|(c&63));
    if(c<0x10000)return push(s,n,cap,0xe0|(c>>12))&&push(s,n,cap,0x80|((c>>6)&63))&&push(s,n,cap,0x80|(c&63));
    return push(s,n,cap,0xf0|(c>>18))&&push(s,n,cap,0x80|((c>>12)&63))&&push(s,n,cap,0x80|((c>>6)&63))&&push(s,n,cap,0x80|(c&63));
}
/* Caller has consumed opening quote. Preserve decoded Unicode exactly,
 * including line breaks; reject embedded NUL, malformed UTF-8, invalid
 * surrogate pairs and overlength strings instead of silently truncating. */
static int string(JsonReader *f,char *s,size_t cap,size_t *n){
    *n=0;
    for(;;){
        int c=next(f);
        if(c<0||c<0x20)return 0;
        if(c=='"')return vto_utf8(s,*n);
        if(c=='\\'){
            c=next(f);
            if(c=='u'){
                int a=hex4(f);if(a<0)return 0;
                unsigned u=(unsigned)a;
                if(u>=0xd800&&u<=0xdbff){
                    if(next(f)!='\\'||next(f)!='u')return 0;
                    int b=hex4(f);if(b<0xdc00||b>0xdfff)return 0;
                    u=0x10000+((u-0xd800)<<10)+(unsigned)(b-0xdc00);
                }
                if(!codepoint(s,n,cap,u))return 0;
                continue;
            }
            switch(c){case '"':case '\\':case '/':break;case 'b':c='\b';break;case 'f':c='\f';break;case 'n':c='\n';break;case 'r':c='\r';break;case 't':c='\t';break;default:return 0;}
        }
        if(!push(s,n,cap,(unsigned)c))return 0;
    }
}
int vto_import_json(VtoIndex *x,const char *source){
    if(!x||x->writing!=1||!source_ok(source))return fail(x,VTO_INVALID);
    FILE *f=fopen(source,"rb");if(!f)return fail(x,VTO_ERROR);
    JsonReader r={.file=f};
    char k[VTO_KEY_MAX],v[VTO_TEXT_MAX];size_t kn,vn;
    int rc=VTO_INVALID,c=fgetc(f);
    if(c==0xef){if(fgetc(f)!=0xbb||fgetc(f)!=0xbf)goto done;}
    else if(c==EOF||ungetc(c,f)==EOF)goto done;
    if(nonws(&r)!='{')goto done;
    c=nonws(&r);
    if(c=='}')goto done; /* an empty dataset is not useful */
    for(;;){
        if(c!='"'||!string(&r,k,sizeof(k),&kn)||nonws(&r)!=':'||nonws(&r)!='"'||!string(&r,v,sizeof(v),&vn)){rc=VTO_INVALID;goto done;}
        rc=vto_add(x,k,kn,v,vn);if(rc!=VTO_EXACT)goto done;
        c=nonws(&r);if(c=='}')break;
        if(c!=','){rc=VTO_INVALID;goto done;}
        c=nonws(&r);
    }
    if(nonws(&r)!=EOF||ferror(f))rc=VTO_INVALID;
done:
    if(fclose(f)&&rc==VTO_EXACT)rc=VTO_ERROR;
    return rc==VTO_EXACT?rc:fail(x,rc);
}
static int ident(const char *s){
    if(!s||!*s||strlen(s)>63||!((*s>='A'&&*s<='Z')||(*s>='a'&&*s<='z')||*s=='_'))return 0;
    for(;*s;s++)if(!((*s>='A'&&*s<='Z')||(*s>='a'&&*s<='z')||(*s>='0'&&*s<='9')||*s=='_'))return 0;
    return 1;
}
static int standalone(const char *path){
    char extra[1024];size_t n=strlen(path);if(n+10>=sizeof(extra))return 0;
    const char *suffix[]={"-wal","-shm","-journal"};
    for(unsigned i=0;i<3;i++){
        snprintf(extra,sizeof(extra),"%s%s",path,suffix[i]);struct stat st;
        if(!stat(extra,&st)||errno!=ENOENT)return 0;
    }
    FILE *f=fopen(path,"rb");if(!f)return 0;
    unsigned char header[100];size_t r=fread(header,1,sizeof(header),f);fclose(f);
    return r==sizeof(header)&&!memcmp(header,"SQLite format 3\0",16)&&header[18]==1&&header[19]==1;
}
/* Verified Flamecho/Luna export variant: exactly one rengong string.
 * Do not guess another engine or silently accept conflicting fields. */
static int luna_text(const char *json,size_t len,char *out,size_t *n){
    JsonReader r={.data=(const unsigned char*)json,.len=len};char field[64];size_t fn;
    return json&&len&&nonws(&r)=='{'&&nonws(&r)=='"'&&string(&r,field,sizeof(field),&fn)&&
        fn==7&&!memcmp(field,"rengong",7)&&nonws(&r)==':'&&nonws(&r)=='"'&&
        string(&r,out,VTO_TEXT_MAX,n)&&nonws(&r)=='}'&&nonws(&r)==EOF;
}
static int import_sqlite(VtoIndex *x,const char *source,const char *table,const char *key,const char *text,int luna){
    if(!x||x->writing!=1||!ident(table)||!ident(key)||!ident(text)||!strcmp(key,text)||!source_ok(source)||!standalone(source))return fail(x,VTO_INVALID);
    sqlite3 *db=0;sqlite3_stmt *s=0;int rc=VTO_ERROR;
    if(sqlite3_open_v2(source,&db,SQLITE_OPEN_READONLY,0)!=SQLITE_OK)goto done;
    sqlite3_limit(db,SQLITE_LIMIT_LENGTH,32768);sqlite3_limit(db,SQLITE_LIMIT_SQL_LENGTH,4096);sqlite3_limit(db,SQLITE_LIMIT_COLUMN,64);
    if(sqlite3_exec(db,"PRAGMA cache_size=64; PRAGMA temp_store=FILE;",0,0,0)!=SQLITE_OK)goto done;
    /* Only accept an ordinary table (not a view or virtual table). Mapping
     * is explicit; no executable SQL is accepted from imported metadata. */
    if(sqlite3_prepare_v2(db,"SELECT sql FROM sqlite_master WHERE type='table' AND name=?1",-1,&s,0)!=SQLITE_OK||
       sqlite3_bind_text(s,1,table,-1,SQLITE_TRANSIENT)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW)goto done;
    const char *schema=(const char *)sqlite3_column_text(s,0);
    if(!schema||strncmp(schema,"CREATE TABLE",12)||sqlite3_step(s)!=SQLITE_DONE)goto done;
    sqlite3_finalize(s);s=0;
    /* SQLite can interpret a quoted unknown column as a string literal.
     * Verify both column names through schema introspection first. */
    char query[256];snprintf(query,sizeof(query),"PRAGMA table_info(\"%s\")",table);
    if(sqlite3_prepare_v2(db,query,-1,&s,0)!=SQLITE_OK)goto done;
    unsigned has_k=0,has_v=0;int step;
    while((step=sqlite3_step(s))==SQLITE_ROW){const char *name=(const char *)sqlite3_column_text(s,1);if(name){has_k+=!strcmp(name,key);has_v+=!strcmp(name,text);}}
    if(step!=SQLITE_DONE||has_k!=1||has_v!=1)goto done;
    sqlite3_finalize(s);s=0;
    if(x->total){
        snprintf(query,sizeof(query),"SELECT count(*) FROM \"%s\"",table);
        if(sqlite3_prepare_v2(db,query,-1,&s,0)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW)goto done;
        int total=sqlite3_column_int(s,0);
        if(total<=0||(unsigned)total>VTO_ROW_MAX){rc=VTO_LIMIT;goto done;}
        x->total(x->progress_ctx,(uint32_t)total);
        sqlite3_finalize(s);s=0;
    }
    snprintf(query,sizeof(query),"SELECT \"%s\",\"%s\" FROM \"%s\"",key,text,table);
    if(sqlite3_prepare_v2(db,query,-1,&s,0)!=SQLITE_OK)goto done;
    unsigned count=0;
    char decoded[VTO_TEXT_MAX];
    while((step=sqlite3_step(s))==SQLITE_ROW){
        if(sqlite3_column_type(s,0)!=SQLITE_TEXT||sqlite3_column_type(s,1)!=SQLITE_TEXT){rc=VTO_INVALID;goto done;}
        const char *k=(const char *)sqlite3_column_text(s,0),*v=(const char *)sqlite3_column_text(s,1);
        int kn=sqlite3_column_bytes(s,0),vn=sqlite3_column_bytes(s,1);
        if(kn<=0||vn<=0){rc=VTO_INVALID;goto done;}
        size_t n=(size_t)vn;
        if(luna){if(!luna_text(v,n,decoded,&n)){rc=VTO_INVALID;goto done;}v=decoded;}
        rc=vto_add(x,k,(size_t)kn,v,n);if(rc!=VTO_EXACT)goto done;
        count++;
    }
    rc=step==SQLITE_DONE&&count?VTO_EXACT:VTO_INVALID;
done:
    if(s)sqlite3_finalize(s);
    if(db)sqlite3_close(db);
    return rc==VTO_EXACT?rc:fail(x,rc);
}
int vto_import_sqlite(VtoIndex *x,const char *source,const char *table,const char *key,const char *text){
    return import_sqlite(x,source,table,key,text,0);
}
int vto_import_luna(VtoIndex *x,const char *source){
    return import_sqlite(x,source,"artificialtrans","source","machineTrans",1);
}
