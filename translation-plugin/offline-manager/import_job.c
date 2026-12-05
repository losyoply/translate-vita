#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "import_job.h"
#include "../offline-db/index.h"
#ifdef VTO_EMBEDDED_SQLITE
#include "../offline-db/scoped_vfs.h"
#endif
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include <unistd.h>
#ifdef VTO_VITA
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/sysmodule.h>
#endif
#define PATH_CAP 768
/* 0 absent, 1 directory, 2 regular file, -1 other/error. */
static int kind(const char *p){
#ifdef VTO_VITA
    SceIoStat s;int r=sceIoGetstat(p,&s);if(r==(int)0x80010002)return 0;if(r<0)return -1;
    return SCE_S_ISDIR(s.st_mode)?1:SCE_S_ISREG(s.st_mode)?2:-1;
#else
    struct stat s;if(lstat(p,&s))return errno==ENOENT?0:-1;
    return S_ISDIR(s.st_mode)?1:S_ISREG(s.st_mode)?2:-1;
#endif
}
static int mkdir_new(const char *p){
#ifdef VTO_VITA
    return sceIoMkdir(p,0777)>=0;
#else
    return mkdir(p,0700)==0;
#endif
}
static int ensure(const char *p){int k=kind(p);return k==1||(k==0&&mkdir_new(p)&&kind(p)==1);}
static int remove_file(const char *p){
    int k=kind(p);if(!k)return 1;if(k!=2)return 0;
#ifdef VTO_VITA
    return sceIoRemove(p)>=0;
#else
    return unlink(p)==0;
#endif
}
static int remove_dir(const char *p){
#ifdef VTO_VITA
    return sceIoRmdir(p)>=0;
#else
    return rmdir(p)==0;
#endif
}
static int move(const char *a,const char *b){
    if(kind(b)!=0)return 0;
#ifdef VTO_VITA
    return sceIoRename(a,b)>=0;
#else
    return rename(a,b)==0;
#endif
}
static int join(char *out,size_t n,const char *a,const char *b){int k=snprintf(out,n,"%s/%s",a,b);return k>0&&(size_t)k<n;}
int vou_make_dirs(const char *root){char p[PATH_CAP];return root&&ensure(root)&&join(p,sizeof(p),root,"import")&&ensure(p)&&join(p,sizeof(p),root,"index")&&ensure(p);}
unsigned vou_job_state(const VouImportJob *j){return __atomic_load_n(&j->state,__ATOMIC_ACQUIRE);}
unsigned vou_job_rows(const VouImportJob *j){return __atomic_load_n(&j->rows,__ATOMIC_RELAXED);}
static void state(VouImportJob *j,unsigned s){__atomic_store_n(&j->state,s,__ATOMIC_RELEASE);}
void vou_job_cancel(VouImportJob *j){if(vou_job_state(j)==VOU_JOB_WORK)__atomic_store_n(&j->cancel,1,__ATOMIC_RELEASE);}
static int progress(void *ctx,uint32_t n){VouImportJob *j=ctx;__atomic_store_n(&j->rows,n,__ATOMIC_RELAXED);return __atomic_load_n(&j->cancel,__ATOMIC_ACQUIRE)!=0;}
static void total(void *ctx,uint32_t n){VouImportJob *j=ctx;__atomic_store_n(&j->total,n,__ATOMIC_RELAXED);}
int vou_job_prepare(VouImportJob *j,const char *root,const char *title,const char *source,uint64_t token){
    if(!j||!root||!*root||strlen(root)>=sizeof(j->root)||!title||strlen(title)!=9||!vou_file_kind(source)||!token)return 0;
    for(unsigned i=0;i<9;i++)if(!((title[i]>='A'&&title[i]<='Z')||(title[i]>='0'&&title[i]<='9')))return 0;
    if(vou_job_state(j)==VOU_JOB_WORK||vou_job_state(j)==VOU_JOB_COMMIT)return 0;
    memset(j,0,sizeof(*j));strcpy(j->root,root);strcpy(j->title,title);strcpy(j->source,source);j->token=token;state(j,VOU_JOB_WORK);return 1;
}
static int meta(VtoIndex *x,const char *source){
    sqlite3_stmt *s=0;
    int ok=sqlite3_exec(x->db,"CREATE TABLE vto_pack(source_name TEXT NOT NULL,imported_rows INTEGER NOT NULL)",0,0,0)==SQLITE_OK&&
        sqlite3_prepare_v2(x->db,"INSERT INTO vto_pack VALUES(?1,?2)",-1,&s,0)==SQLITE_OK&&
        sqlite3_bind_text(s,1,source,-1,SQLITE_TRANSIENT)==SQLITE_OK&&sqlite3_bind_int(s,2,(int)x->rows)==SQLITE_OK&&sqlite3_step(s)==SQLITE_DONE;
    if(s)sqlite3_finalize(s);
    return ok;
}
static int verify(const char *p,const char *title,unsigned rows){
    VtoIndex x={0};sqlite3_stmt *s=0;int ok=0;
    if(vto_open(&x,p,title)!=VTO_EXACT)goto end;
    if(sqlite3_prepare_v2(x.db,"SELECT count(*) FROM vto_lines",-1,&s,0)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW)goto end;
    int n=sqlite3_column_int(s,0);if(n<=0||(unsigned)n>rows||sqlite3_step(s)!=SQLITE_DONE)goto end;
    sqlite3_finalize(s);s=0;
    ok=sqlite3_prepare_v2(x.db,"PRAGMA integrity_check",-1,&s,0)==SQLITE_OK&&sqlite3_step(s)==SQLITE_ROW&&sqlite3_column_text(s,0)&&!strcmp((const char*)sqlite3_column_text(s,0),"ok")&&sqlite3_step(s)==SQLITE_DONE;
end:
    if(s)sqlite3_finalize(s);
    vto_close(&x);return ok;
}
static int cleanup(const char *dir,const char *db){
    char p[PATH_CAP];int ok=1;
    const char *suffix[]={"-journal","-wal","-shm"};
    for(unsigned i=0;i<3;i++){int n=snprintf(p,sizeof(p),"%s%s",db,suffix[i]);if(n<0||(size_t)n>=sizeof(p)||!remove_file(p))ok=0;}
    if(!remove_file(db))ok=0;
    return ok&&remove_dir(dir);
}
void vou_job_run(VouImportJob *j){
    if(!j||vou_job_state(j)!=VOU_JOB_WORK)return;
    char src[PATH_CAP],parent[PATH_CAP],stage[PATH_CAP],dest[PATH_CAP],db[PATH_CAP],name[48];
    VtoIndex x={0};int rc=VOU_JOB_DIR,owned=0;
#ifdef VTO_EMBEDDED_SQLITE
    uint64_t started=vto_vfs_now_us();int measured=0;
#endif
    if(!vou_make_dirs(j->root)||!join(parent,sizeof(parent),j->root,"import")||!join(src,sizeof(src),parent,j->source)||kind(src)!=2)goto end;
    if(!join(parent,sizeof(parent),j->root,"index")||!join(dest,sizeof(dest),parent,j->title)||!ensure(dest))goto end;
    memcpy(parent,dest,strlen(dest)+1);
    snprintf(name,sizeof(name),"p%016llx",(unsigned long long)j->token);
    if(!join(dest,sizeof(dest),parent,name)||kind(dest)!=0)goto end;
    snprintf(name,sizeof(name),".pending-%016llx",(unsigned long long)j->token);
    if(!join(stage,sizeof(stage),parent,name)||!join(db,sizeof(db),stage,"index.sqlite")||kind(stage)!=0||!mkdir_new(stage))goto end;
    owned=1;
    if(progress(j,0)){rc=VTO_CANCELLED;goto end;}
#if defined(VTO_EMBEDDED_SQLITE)
    rc=VOU_JOB_SQLITE;
    if(!vto_vfs_scope(j->root,db)){j->detail=-101;goto end;}
    if(sqlite3_libversion_number()!=3054001){j->detail=-102;goto end;}
    int init=sqlite3_initialize();if(init!=SQLITE_OK){j->detail=init;goto end;}
    /* Single worker owns all SQLite connections. Cap engine allocation;
     * this is not a cap on the whole process or framebuffer. */
    sqlite3_hard_heap_limit64(8*1024*1024);
    sqlite3_memory_highwater(1);measured=1;
#elif defined(VTO_VITA)
    rc=VOU_JOB_SQLITE;
    if(sceSysmoduleIsLoaded(SCE_SYSMODULE_SQLITE)<0&&sceSysmoduleLoadModule(SCE_SYSMODULE_SQLITE)<0)goto end;
    if(sqlite3_initialize()!=SQLITE_OK||sqlite3_libversion_number()<3007000)goto end;
#endif
    rc=vto_create_in_stage(&x,db,j->title);if(rc!=VTO_EXACT)goto end;
    vto_progress(&x,progress,j);
    x.total=total;
    rc=vou_file_kind(j->source)==VOU_JSON?vto_import_json(&x,src):vto_import_luna(&x,src);
    if(rc!=VTO_EXACT)goto end;
    if(progress(j,x.rows)){rc=VTO_CANCELLED;goto end;}
    state(j,VOU_JOB_COMMIT); /* cancellation cutoff; finish transaction safely */
    if(progress(j,x.rows)){rc=VTO_CANCELLED;goto end;}
    unsigned rows=x.rows;
    if(!meta(&x,j->source)){rc=VTO_ERROR;goto end;}
    rc=vto_finish(&x);if(rc!=VTO_EXACT)goto end;
    vto_close(&x);
#ifdef VTO_EMBEDDED_SQLITE
    if(!vto_vfs_flush_stage()){rc=VOU_JOB_PUBLISH;goto end;}
#endif
    if(!verify(db,j->title,rows)){rc=VOU_JOB_VERIFY;goto end;}
    if(!move(stage,dest)){rc=VOU_JOB_PUBLISH;goto end;}
    owned=0;memcpy(j->published,dest,strlen(dest)+1);rc=VTO_EXACT;
end:
#ifdef VTO_EMBEDDED_SQLITE
    if(rc!=VTO_EXACT&&!j->detail)j->detail=vto_vfs_last_io();
#endif
    vto_close(&x);
    if(owned&&!cleanup(stage,db))rc=VOU_JOB_CLEANUP;
#ifdef VTO_EMBEDDED_SQLITE
    if(measured){VtoIoStats st=vto_vfs_stats();j->read_calls=st.read_calls;j->write_calls=st.write_calls;j->read_bytes=st.read_bytes;j->write_bytes=st.write_bytes;j->sync_calls=st.sync_calls;j->sync_us=st.sync_us;j->peak_bytes=(uint64_t)sqlite3_memory_highwater(0);}
    j->elapsed_ms=(unsigned)((vto_vfs_now_us()-started)/1000);
#endif
    j->result=rc;
    state(j,rc==VTO_EXACT?VOU_JOB_OK:rc==VTO_CANCELLED?VOU_JOB_CANCEL:VOU_JOB_FAIL);
}
