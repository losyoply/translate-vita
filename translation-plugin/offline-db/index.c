#include "index.h"
#include "match.h"
#include "fuzzy_policy.h"
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#ifndef VTO_IMPORT_CACHE_KIB
#define VTO_IMPORT_CACHE_KIB 4096
#endif
#define VTO_STR1(x) #x
#define VTO_STR(x) VTO_STR1(x)
#if !defined(VTO_VITA) || defined(VTO_EMBEDDED_SQLITE)
/* The release uses embedded SQLite. Bound legacy scans even when there is
 * no length index; older platform SQLite retains the explicit row cap. */
#define VTO_FUZZY_VM_GUARD 1
typedef struct {unsigned remaining;int exceeded,cancelled;VtoCancel cancel;void *ctx;} VtoFuzzyGuard;
static int fuzzy_vm_guard(void *ctx){VtoFuzzyGuard *g=ctx;if(g->cancel&&g->cancel(g->ctx)){g->cancelled=1;return 1;}if(g->remaining)g->remaining--;if(!g->remaining)g->exceeded=1;return g->exceeded;}
#endif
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
    if(x->norm_insert)sqlite3_finalize(x->norm_insert);
    if(x->norm_conflict)sqlite3_finalize(x->norm_conflict);
    if(x->norm_lookup)sqlite3_finalize(x->norm_lookup);
    if(x->fuzzy_lookup)sqlite3_finalize(x->fuzzy_lookup);
    if(x->prefix_lookup)sqlite3_finalize(x->prefix_lookup);
    if(x->norm_prefix_lookup)sqlite3_finalize(x->norm_prefix_lookup);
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
    if(!exec(x->db,"CREATE TABLE vto_normalized(src TEXT PRIMARY KEY COLLATE BINARY NOT NULL,dst TEXT NOT NULL,ambiguous INTEGER NOT NULL DEFAULT 0) WITHOUT ROWID;")||
       !prep(x->db,&x->norm_insert,"INSERT OR IGNORE INTO vto_normalized(src,dst) VALUES(?1,?2)")||
       !prep(x->db,&x->norm_conflict,"UPDATE vto_normalized SET ambiguous=1 WHERE src=?1 AND dst<>?2 COLLATE BINARY AND ambiguous=0"))goto bad;
    /* Keep imports cancellable: maintain the optional length index per row. */
    if(sqlite3_libversion_number()>=3009000&&!exec(x->db,"CREATE INDEX vto_fuzzy_len_v1 ON vto_normalized(length(src));"))goto bad;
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
    char norm[VTO_KEY_MAX+1];size_t nn=vto_normalize(k,kn,norm);
    if(nn){sqlite3_stmt *ns[]={x->norm_insert,x->norm_conflict};for(unsigned i=0;i<2;i++){
        sqlite3_stmt *s=ns[i];int ok=bindstr(s,1,norm,nn)&&bindstr(s,2,v,vn)&&sqlite3_step(s)==SQLITE_DONE;
        if(!reset(s)||!ok){x->writing=2;return VTO_ERROR;}
    }}
    x->rows++;return VTO_EXACT;
}
int vto_finish(VtoIndex *x){
    if(!x||x->writing!=1||!x->rows)return VTO_INVALID;
    sqlite3_finalize(x->insert);x->insert=0;sqlite3_finalize(x->conflict);x->conflict=0;
    sqlite3_finalize(x->norm_insert);x->norm_insert=0;sqlite3_finalize(x->norm_conflict);x->norm_conflict=0;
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
    /* Optional extension, deliberately compatible with already imported v1. */
    if(prep(x->db,&x->norm_lookup,"SELECT dst,ambiguous FROM vto_normalized WHERE src=?1 COLLATE BINARY")){
        /* The length index covers src (the WITHOUT ROWID primary key).
         * Read translations only for best-score candidates. */
        if(prep(x->db,&x->fuzzy_lookup,"SELECT src FROM vto_normalized INDEXED BY vto_fuzzy_len_v1 WHERE length(src) BETWEEN ?1 AND ?2 LIMIT 50001"))x->fuzzy_indexed=1;
        else if(!prep(x->db,&x->fuzzy_lookup,
#ifdef VTO_FUZZY_VM_GUARD
            "SELECT src FROM vto_normalized WHERE length(src) BETWEEN ?1 AND ?2 LIMIT 50001"
#else
            "SELECT src FROM vto_normalized LIMIT 50001"
#endif
            ))goto bad;
    }else{x->norm_lookup=0;}
    return VTO_EXACT;
bad:
    if(s)sqlite3_finalize(s);
    vto_close(x);return VTO_ERROR;
}
static int lookup_stmt(sqlite3_stmt *s,const char *k,size_t kn,char *out,size_t cap,size_t *n){
    if(n)*n=0;
    if(out&&cap)out[0]=0;
    if(!s||!out||!cap||!n||kn>VTO_KEY_MAX||!vto_utf8(k,kn))return VTO_INVALID;
    int r=VTO_ERROR;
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
int vto_lookup(VtoIndex *x,const char *k,size_t kn,char *out,size_t cap,size_t *n){return lookup_stmt(x?x->lookup:0,k,kn,out,cap,n);}
static int lookup_exact_norm(VtoIndex *x,const char *k,size_t kn,char *out,size_t cap,size_t *n){
    int r=vto_lookup(x,k,kn,out,cap,n);if(r!=VTO_MISS||!x->norm_lookup)return r;
    char norm[VTO_KEY_MAX+1];size_t nn=vto_normalize(k,kn,norm);if(!nn)return VTO_MISS;
    return lookup_stmt(x->norm_lookup,norm,nn,out,cap,n);
}
int vto_lookup_layout(VtoIndex *x,const char *k,size_t kn,char *out,size_t cap,size_t *n,char *resolved,size_t *resolved_n){
    if(resolved_n)*resolved_n=0;
    int r=lookup_exact_norm(x,k,kn,out,cap,n);
    const char *found=k;size_t fn=kn;
    char variant[VTO_KEY_MAX+1];
    if(r==VTO_MISS&&kn<=VTO_KEY_MAX&&vto_utf8(k,kn)){
        memcpy(variant,k,kn);variant[kn]=0;
        size_t vn=vto_unwrap(variant,kn);
        if(vn&&vn<kn){r=lookup_exact_norm(x,variant,vn,out,cap,n);found=variant;fn=vn;}
        if(r==VTO_MISS&&vn){
            size_t cn=vto_compact_layout(variant,vn);
            if(cn&&cn<vn){r=lookup_exact_norm(x,variant,cn,out,cap,n);found=variant;fn=cn;}
        }
    }
    if(r==VTO_EXACT&&resolved_n){
        if(resolved){memmove(resolved,found,fn);resolved[fn]=0;}
        *resolved_n=fn;
    }
    return r;
}
/* The lexicographic successor is sufficient: all longer keys with this
 * prefix are contiguous immediately after it. No LIKE wildcard or scan. */
static int prefix_stmt(VtoIndex *x,sqlite3_stmt **s,const char *sql,const char *k,size_t kn){
    if(!*s&&!prep(x->db,s,sql))return VTO_ERROR;
    int r=VTO_ERROR;
    if(bindstr(*s,1,k,kn)){
        int rc=sqlite3_step(*s);
        if(rc==SQLITE_DONE)r=VTO_MISS;
        else if(rc==SQLITE_ROW&&sqlite3_column_type(*s,0)==SQLITE_TEXT){
            const char *p=(const char*)sqlite3_column_text(*s,0);int n=sqlite3_column_bytes(*s,0);
            if(p&&n>0&&(unsigned)n<=VTO_KEY_MAX&&vto_utf8(p,(size_t)n))
                r=(size_t)n>kn&&!memcmp(p,k,kn)?VTO_EXACT:VTO_MISS;
        }
    }
    if(!reset(*s))r=VTO_ERROR;
    return r;
}
static int prefix_variant(VtoIndex *x,const char *k,size_t n){
    int r=prefix_stmt(x,&x->prefix_lookup,"SELECT src FROM vto_lines WHERE src>?1 COLLATE BINARY ORDER BY src COLLATE BINARY LIMIT 1",k,n);
    if(r!=VTO_MISS||!x->norm_lookup)return r;
    char norm[VTO_KEY_MAX+1];size_t nn=vto_normalize(k,n,norm);if(!nn)return VTO_MISS;
    return prefix_stmt(x,&x->norm_prefix_lookup,"SELECT src FROM vto_normalized WHERE src>?1 COLLATE BINARY ORDER BY src COLLATE BINARY LIMIT 1",norm,nn);
}
int vto_has_prefix(VtoIndex *x,const char *k,size_t n){
    if(!x||!x->db||x->writing||!k||!n||n>VTO_KEY_MAX||!vto_utf8(k,n))return VTO_INVALID;
    int r=prefix_variant(x,k,n);if(r!=VTO_MISS)return r;
    char variant[VTO_KEY_MAX+1];memcpy(variant,k,n);variant[n]=0;
    size_t vn=vto_unwrap(variant,n);
    if(vn&&vn<n){r=prefix_variant(x,variant,vn);if(r!=VTO_MISS)return r;}
    size_t cn=vto_compact_layout(variant,vn);
    return cn&&cn<vn?prefix_variant(x,variant,cn):VTO_MISS;
}
int vto_lookup_match_cancel(VtoIndex *x,const char *k,size_t kn,char *out,size_t cap,size_t *n,int fuzzy,VtoCancel cancel,void *ctx){
    int r=vto_lookup_layout(x,k,kn,out,cap,n,0,0);
    if(r!=VTO_MISS||!fuzzy||!x->fuzzy_lookup)return r;
    char norm[VTO_KEY_MAX+1];size_t nn=vto_normalize(k,kn,norm);if(!nn)return VTO_MISS;
    if(!vto_fuzzy_setting_valid((unsigned)fuzzy))return VTO_INVALID;
    unsigned threshold=vto_fuzzy_threshold((unsigned)fuzzy);if(threshold>=100)return VTO_MISS;
    if(cancel&&cancel(ctx))return VTO_CANCELLED;
    uint32_t query[VTO_KEY_MAX],candidate[VTO_KEY_MAX];unsigned qn=vto_codepoints(norm,nn,query);if(qn<3)return VTO_MISS;
    uint16_t freq[VTO_FREQ_BUCKETS];vto_freq_init(freq,query,qn);
    VtoWordPattern word;vto_word_init(&word,query,qn);
    /* Any candidate meeting the threshold must lie in this length interval.
     * No prefix requirement: missing opening quotes still qualify. */
    unsigned low=(qn*threshold+99)/100,high=vto_min(VTO_KEY_MAX,qn*100/threshold);
    sqlite3_stmt *s=x->fuzzy_lookup;unsigned count=0,best_d=0,best_den=0;int rc=SQLITE_DONE;r=VTO_MISS;
    uint32_t budget=12000000u,decode_budget=4000000u;
#ifdef VTO_FUZZY_VM_GUARD
    VtoFuzzyGuard guard={1500,0,0,cancel,ctx};sqlite3_progress_handler(x->db,1024,fuzzy_vm_guard,&guard);
    int bounded_length=1;
#else
    int bounded_length=x->fuzzy_indexed;
#endif
    if(bounded_length&&(sqlite3_bind_int(s,1,(int)low)!=SQLITE_OK||sqlite3_bind_int(s,2,(int)high)!=SQLITE_OK)){r=VTO_ERROR;goto done;}
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        if(cancel&&cancel(ctx)){r=VTO_CANCELLED;goto done;}
        if(++count>50000){r=VTO_LIMIT;break;}
        const char *key=(const char*)sqlite3_column_text(s,0);int len=sqlite3_column_bytes(s,0);
        if(!key||len<=0||(unsigned)len>VTO_KEY_MAX){r=VTO_ERROR;break;}
        if(decode_budget<(unsigned)len){r=VTO_LIMIT;break;}decode_budget-=(unsigned)len;
        unsigned cn=vto_codepoints(key,(size_t)len,candidate);if(!cn){r=VTO_ERROR;break;}
        if(cn<low||cn>high)continue;
        unsigned den=vto_max(qn,cn),cutoff=den*(100-threshold)/100;
        if(best_den)cutoff=vto_min(cutoff,best_d*den/best_den);
        if(!vto_freq_possible(freq,qn,candidate,cn,cutoff))continue;
        unsigned d=word.n?vto_word_edit(&word,candidate,cn,cutoff,&budget):vto_edit(query,qn,candidate,cn,cutoff,&budget);
        if(d==UINT32_MAX){r=VTO_LIMIT;break;}if(d>cutoff)continue;
        int better=!best_den||d*best_den<best_d*den;
        int tied=best_den&&d*best_den==best_d*den;
        if(!better&&!tied)continue;
        if(better){best_d=d;best_den=den;r=lookup_stmt(x->norm_lookup,key,(size_t)len,out,cap,n);
            if(r!=VTO_EXACT&&r!=VTO_AMBIGUOUS){if(r==VTO_MISS)r=VTO_ERROR;break;}
        }else if(r==VTO_EXACT){char other[VTO_TEXT_MAX+1];size_t on=0;
            int status=lookup_stmt(x->norm_lookup,key,(size_t)len,other,sizeof(other),&on);
            if(status==VTO_AMBIGUOUS||(status==VTO_EXACT&&(on!=*n||memcmp(out,other,on))))r=VTO_AMBIGUOUS;
            else if(status!=VTO_EXACT){r=status==VTO_MISS?VTO_ERROR:status;break;}
        }
    }
    if(rc!=SQLITE_DONE&&rc!=SQLITE_ROW)r=VTO_ERROR;
done:
    {int cancelled=r==VTO_CANCELLED||(cancel&&cancel(ctx));
#ifdef VTO_FUZZY_VM_GUARD
    sqlite3_progress_handler(x->db,0,0,0);
    cancelled=cancelled||guard.cancelled;
#endif
    if(!reset(s))r=VTO_ERROR;
#ifdef VTO_FUZZY_VM_GUARD
    if(guard.exceeded)r=VTO_LIMIT;
#endif
    if(cancelled)r=VTO_CANCELLED;}
    if(r!=VTO_EXACT){out[0]=0;*n=0;}return r;
}
int vto_lookup_match(VtoIndex *x,const char *k,size_t kn,char *out,size_t cap,size_t *n,int fuzzy){return vto_lookup_match_cancel(x,k,kn,out,cap,n,fuzzy,0,0);}
