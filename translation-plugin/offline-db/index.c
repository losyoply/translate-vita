#include "index.h"
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#ifndef VTO_IMPORT_CACHE_KIB
#define VTO_IMPORT_CACHE_KIB 4096
#endif
#define VTO_STR1(x) #x
#define VTO_STR(x) VTO_STR1(x)
#ifdef VTO_VITA
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#endif

static int title_ok(const char *s){
    if(!s||strlen(s)!=9)return 0;
    for(unsigned i=0;i<9;i++)if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')))return 0;
    return 1;
}
static int exec(sqlite3 *db,const char *sql){return sqlite3_exec(db,sql,0,0,0)==SQLITE_OK;}
static int prep(sqlite3 *db,sqlite3_stmt **st,const char *sql){return sqlite3_prepare_v2(db,sql,-1,st,0)==SQLITE_OK;}
static void limits(sqlite3 *db){
    /* 64 * 4096-byte pages for indexes we create. Source page sizes may
     * differ. This is a cache target, not a guarantee of process RAM. */
    sqlite3_limit(db,SQLITE_LIMIT_LENGTH,32768);
    sqlite3_limit(db,SQLITE_LIMIT_SQL_LENGTH,4096);
    sqlite3_limit(db,SQLITE_LIMIT_COLUMN,64);
    sqlite3_limit(db,SQLITE_LIMIT_EXPR_DEPTH,32);
}
static int open_db(sqlite3 **db,const char *path,int flags){
    if(!path||!*path||sqlite3_open_v2(path,db,flags,0)!=SQLITE_OK)return 0;
    limits(*db);
    return exec(*db,"PRAGMA cache_size=64; PRAGMA temp_store=FILE;");
}
static int reset(sqlite3_stmt *s){int rc=sqlite3_reset(s);int c=sqlite3_clear_bindings(s);return rc==SQLITE_OK&&c==SQLITE_OK;}
static int bindstr(sqlite3_stmt *s,int pos,const char *b,size_t n){return sqlite3_bind_text(s,pos,b,(int)n,SQLITE_TRANSIENT)==SQLITE_OK;}
void vto_close(VtoIndex *x){
    if(!x)return;
    if(x->lookup)sqlite3_finalize(x->lookup);
    if(x->insert)sqlite3_finalize(x->insert);
    if(x->conflict)sqlite3_finalize(x->conflict);
    if(x->db){if(x->writing)exec(x->db,"ROLLBACK");sqlite3_close(x->db);}
    memset(x,0,sizeof(*x));
}
static int create_index(VtoIndex *x,const char *path,const char *title,int staged){
    if(!x||!path||!*path||!title_ok(title))return VTO_INVALID;
    memset(x,0,sizeof(*x));
#ifdef VTO_VITA
    if(staged){
        SceIoStat st;int rc=sceIoGetstat(path,&st);
        if(rc!=(int)0x80010002)return rc>=0?VTO_EXISTS:VTO_ERROR;
        SceUID fd=sceIoOpen(path,SCE_O_CREAT|SCE_O_WRONLY,0666);
        if(fd<0||sceIoClose(fd)<0)return VTO_ERROR;
    }else
#else
    (void)staged;
#endif
    {
        int fd=open(path,O_CREAT|O_EXCL|O_WRONLY,0666);
        if(fd<0)return errno==EEXIST?VTO_EXISTS:VTO_ERROR;
        if(close(fd))return VTO_ERROR;
    }
    sqlite3_stmt *s=0;
    int fast=0;
#if defined(VTO_EMBEDDED_SQLITE) && !defined(VTO_IMPORT_BASELINE)
    fast=staged;
#endif
    if(!open_db(&x->db,path,SQLITE_OPEN_READWRITE)||
       !exec(x->db,fast?"PRAGMA page_size=4096; PRAGMA cache_size=-" VTO_STR(VTO_IMPORT_CACHE_KIB) "; PRAGMA journal_mode=OFF; PRAGMA synchronous=OFF; BEGIN IMMEDIATE;":"PRAGMA page_size=4096; PRAGMA journal_mode=DELETE; PRAGMA synchronous=FULL; BEGIN IMMEDIATE;"))goto bad;
    x->writing=1;
    if(!exec(x->db,"CREATE TABLE vto_meta(version INTEGER NOT NULL,title TEXT NOT NULL);")||
       !exec(x->db,fast?"CREATE TABLE vto_lines(src TEXT PRIMARY KEY COLLATE BINARY NOT NULL,dst TEXT NOT NULL,ambiguous INTEGER NOT NULL DEFAULT 0) WITHOUT ROWID;":"CREATE TABLE vto_lines(src TEXT PRIMARY KEY COLLATE BINARY NOT NULL,dst TEXT NOT NULL,ambiguous INTEGER NOT NULL DEFAULT 0);")||
       !prep(x->db,&s,"INSERT INTO vto_meta VALUES(1,?1)")||!bindstr(s,1,title,9)||sqlite3_step(s)!=SQLITE_DONE)goto bad;
    sqlite3_finalize(s);s=0;
    if(fast){
        if(!prep(x->db,&x->insert,"INSERT INTO vto_lines(src,dst) VALUES(?1,?2) ON CONFLICT(src) DO UPDATE SET ambiguous=1 WHERE vto_lines.ambiguous=0 AND vto_lines.dst<>excluded.dst COLLATE BINARY"))goto bad;
    }else if(!prep(x->db,&x->insert,"INSERT OR IGNORE INTO vto_lines(src,dst) VALUES(?1,?2)")||
       !prep(x->db,&x->conflict,"UPDATE vto_lines SET ambiguous=1 WHERE src=?1 AND dst<>?2 COLLATE BINARY AND ambiguous=0"))goto bad;
    return VTO_EXACT;
bad:
    if(s)sqlite3_finalize(s);
    vto_close(x);return VTO_ERROR;
}
int vto_create(VtoIndex *x,const char *path,const char *title){return create_index(x,path,title,0);}
int vto_create_in_stage(VtoIndex *x,const char *path,const char *title){return create_index(x,path,title,1);}
void vto_progress(VtoIndex *x,VtoProgress cb,void *ctx){if(x){x->progress=cb;x->progress_ctx=ctx;}}
int vto_add(VtoIndex *x,const char *k,size_t kn,const char *v,size_t vn){
    if(!x||x->writing!=1)return VTO_ERROR;
    if(x->progress&&x->progress(x->progress_ctx,x->rows)){x->writing=2;return VTO_CANCELLED;}
    if(kn>VTO_KEY_MAX||vn>VTO_TEXT_MAX||!vto_utf8(k,kn)||!vto_utf8(v,vn)){x->writing=2;return VTO_INVALID;}
    if(x->rows>=VTO_ROW_MAX){x->writing=2;return VTO_LIMIT;}
    sqlite3_stmt *ss[2]={x->insert,x->conflict};
    for(unsigned i=0;i<(x->conflict?2u:1u);i++){
        sqlite3_stmt *s=ss[i];
        int ok=bindstr(s,1,k,kn)&&bindstr(s,2,v,vn)&&sqlite3_step(s)==SQLITE_DONE;
        if(!reset(s)||!ok){x->writing=2;return VTO_ERROR;}
    }
    x->rows++;return VTO_EXACT;
}
int vto_finish(VtoIndex *x){
    if(!x||x->writing!=1||!x->rows)return VTO_INVALID;
    sqlite3_finalize(x->insert);x->insert=0;sqlite3_finalize(x->conflict);x->conflict=0;
    if(!exec(x->db,"COMMIT"))return VTO_ERROR;
    x->writing=0;return VTO_EXACT;
}
int vto_open(VtoIndex *x,const char *path,const char *title){
    if(!x||!title_ok(title))return VTO_INVALID;
    memset(x,0,sizeof(*x));sqlite3_stmt *s=0;
    if(!open_db(&x->db,path,SQLITE_OPEN_READONLY)||
       !prep(x->db,&s,"SELECT version,title FROM vto_meta")||sqlite3_step(s)!=SQLITE_ROW||
       sqlite3_column_type(s,0)!=SQLITE_INTEGER||sqlite3_column_int(s,0)!=1||
       sqlite3_column_type(s,1)!=SQLITE_TEXT||sqlite3_column_bytes(s,1)!=9||
       !sqlite3_column_text(s,1)||memcmp(sqlite3_column_text(s,1),title,9)||sqlite3_step(s)!=SQLITE_DONE)goto bad;
    sqlite3_finalize(s);s=0;
    if(!prep(x->db,&x->lookup,"SELECT dst,ambiguous FROM vto_lines WHERE src=?1 COLLATE BINARY"))goto bad;
    return VTO_EXACT;
bad:
    if(s)sqlite3_finalize(s);
    vto_close(x);return VTO_ERROR;
}
int vto_lookup(VtoIndex *x,const char *k,size_t kn,char *out,size_t cap,size_t *n){
    if(n)*n=0;
    if(out&&cap)out[0]=0;
    if(!x||!x->lookup||!out||!cap||!n||kn>VTO_KEY_MAX||!vto_utf8(k,kn))return VTO_INVALID;
    sqlite3_stmt *s=x->lookup;int r=VTO_ERROR;
    if(bindstr(s,1,k,kn)){
        int rc=sqlite3_step(s);
        if(rc==SQLITE_DONE)r=VTO_MISS;
        else if(rc==SQLITE_ROW&&sqlite3_column_type(s,1)==SQLITE_INTEGER){
            int a=sqlite3_column_int(s,1);
            if(a==1)r=VTO_AMBIGUOUS;
            else if(a==0&&sqlite3_column_type(s,0)==SQLITE_TEXT){
                const char *v=(const char *)sqlite3_column_text(s,0);int vn=sqlite3_column_bytes(s,0);
                if(vn>0&&(unsigned)vn<=VTO_TEXT_MAX&&vto_utf8(v,(size_t)vn)){
                    if((size_t)vn>=cap)r=VTO_LIMIT;
                    else{memcpy(out,v,(size_t)vn);out[vn]=0;*n=(size_t)vn;r=VTO_EXACT;}
                }
            }
            if(sqlite3_step(s)!=SQLITE_DONE)r=VTO_ERROR;
        }
    }
    if(!reset(s))r=VTO_ERROR;
    if(r!=VTO_EXACT){out[0]=0;*n=0;}
    return r;
}
