#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "catalog.h"
#include "../offline-db/index.h"
#include "../offline-db/scoped_vfs.h"
#include "../offline-db/selection_record.h"
#include "../offline-db/policy_record.h"
#include "../offline-db/prefs_record.h"
#include "import_job.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef VTO_VITA
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#endif
#define CAP 768
static int title_ok(const char *s){if(!s||strlen(s)!=9)return 0;for(unsigned i=0;i<9;i++)if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')))return 0;return 1;}
int vou_pack_id(const char *s){return vto_pack_id(s);}
static int parent(char *out,const char *root,const char *title){if(!root||!title_ok(title))return 0;int n=snprintf(out,CAP,"%s/index/%s",root,title);return n>0&&n<CAP;}
static int join(char *out,const char *a,const char *b){int n=snprintf(out,CAP,"%s/%s",a,b);return n>0&&n<CAP;}
/* Fixed 32-byte records, two slots. A torn write cannot replace the last
 * valid selection. Generation is LE; hash catches partial/corrupt records,
 * not hostile modification. Neither record contains arbitrary paths. */
typedef VtoSelection Selection;
static Selection read_slot(const char *p){Selection s={0};unsigned char b[33];FILE *f=fopen(p,"rb");if(!f)return s;size_t n=fread(b,1,sizeof(b),f);int ok=!ferror(f);fclose(f);return ok?vto_selection_parse(b,n):s;}
static int write_slot(const char *p,uint32_t gen,const char *id){unsigned char b[32];if(!vto_selection_encode(b,gen,id))return 0;
#ifdef VTO_VITA
    SceUID fd=sceIoOpen(p,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);if(fd<0)return 0;int ok=sceIoWrite(fd,b,sizeof(b))==(int)sizeof(b)&&sceIoSyncByFd(fd,0)>=0;if(sceIoClose(fd)<0)ok=0;
#else
    int fd=open(p,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);if(fd<0)return 0;int ok=write(fd,b,sizeof(b))==(ssize_t)sizeof(b)&&fsync(fd)==0;if(close(fd))ok=0;
#endif
    Selection s=read_slot(p);return ok&&s.valid&&s.gen==gen&&!strcmp(s.id,id);}
static int slots(const char *dir,char *a,char *b,Selection *x,Selection *y){if(!join(a,dir,"selection.a")||!join(b,dir,"selection.b"))return 0;*x=read_slot(a);*y=read_slot(b);return 1;}
static int regular_size(const char *p,uint64_t *n){
#ifdef VTO_VITA
    SceIoStat st;if(sceIoGetstat(p,&st)<0||!SCE_S_ISREG(st.st_mode)||st.st_size<=0)return 0;
#else
    struct stat st;if(lstat(p,&st)||!S_ISREG(st.st_mode)||st.st_size<=0)return 0;
#endif
    *n=(uint64_t)st.st_size;return 1;
}
static int load_pack(VouPack *p,const char *dir,const char *title,const char *id){char sub[CAP],db[CAP];VtoIndex x={0};sqlite3_stmt *s=0;int ok=0;if(!join(sub,dir,id)||!join(db,sub,"index.sqlite")||!regular_size(db,&p->bytes)||vto_open(&x,db,title)!=VTO_EXACT)goto end;
    if(sqlite3_prepare_v2(x.db,"SELECT source_name,imported_rows FROM vto_pack",-1,&s,0)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW||sqlite3_column_type(s,0)!=SQLITE_TEXT||sqlite3_column_type(s,1)!=SQLITE_INTEGER)goto end;
    const char *name=(const char*)sqlite3_column_text(s,0);int n=sqlite3_column_bytes(s,0),rows=sqlite3_column_int(s,1);if(!name||n<=0||n>=(int)sizeof(p->source)||strlen(name)!=(size_t)n||!vou_file_kind(name)||rows<=0||(unsigned)rows>VTO_ROW_MAX)goto end;
    memcpy(p->source,name,(size_t)n+1);p->rows=(uint32_t)rows;strcpy(p->id,id);ok=sqlite3_step(s)==SQLITE_DONE;
end: if(s)sqlite3_finalize(s);vto_close(&x);return ok;}
static void add(VouCatalog *c,const char *dir,const char *title,const char *name){if(!vou_pack_id(name))return;if(c->count>=VOU_PACK_MAX){c->truncated=1;return;}VouPack p={0};if(!load_pack(&p,dir,title,name)){c->invalid++;return;}c->packs[c->count++]=p;}
static int cmp(const void *a,const void *b){return strcmp(((const VouPack*)a)->id,((const VouPack*)b)->id);}
int vou_catalog_scan(VouCatalog *c,const char *root,const char *title){char dir[CAP],a[CAP],b[CAP];Selection x,y;if(!c)return 0;memset(c,0,sizeof(*c));c->selected=VOU_NONE;if(!parent(dir,root,title)||!vto_vfs_readonly(root)||sqlite3_initialize()!=SQLITE_OK){c->error=-1;return 0;}
#ifdef VTO_VITA
    SceUID d=sceIoDopen(dir);if(d<0){if(d==(int)0x80010002)return 1;c->error=d;return 0;}SceIoDirent e;int rc;while((memset(&e,0,sizeof(e)),(rc=sceIoDread(d,&e)))>0)if(SCE_S_ISDIR(e.d_stat.st_mode)&&memchr(e.d_name,0,sizeof(e.d_name)))add(c,dir,title,e.d_name);sceIoDclose(d);if(rc<0){c->error=rc;return 0;}
#else
    DIR *d=opendir(dir);if(!d){if(errno==ENOENT)return 1;c->error=-errno;return 0;}struct dirent *e;while((e=readdir(d)))add(c,dir,title,e->d_name);closedir(d);
#endif
    qsort(c->packs,c->count,sizeof(c->packs[0]),cmp);if(!slots(dir,a,b,&x,&y))return 0;Selection s=vto_selection_latest(x,y);if(s.valid)for(unsigned i=0;i<c->count;i++)if(!strcmp(c->packs[i].id,s.id))c->selected=i;return 1;}
int vou_catalog_select(VouCatalog *c,const char *root,const char *title,unsigned i){char dir[CAP],a[CAP],b[CAP];Selection x,y;VouPack check={0};if(!c||i>=c->count||!parent(dir,root,title)||!vto_vfs_readonly(root)||!load_pack(&check,dir,title,c->packs[i].id)||!slots(dir,a,b,&x,&y))return 0;uint32_t n=x.valid?x.gen:0;if(y.valid&&y.gen>n)n=y.gen;if(n==UINT32_MAX)return 0;const char *target=!x.valid||(y.valid&&x.gen<=y.gen)?a:b;if(!write_slot(target,n+1,check.id))return 0;c->selected=i;return 1;}
static VtoPolicy policy_read(const char *path,int *absent){VtoPolicy p={0};unsigned char b[17];*absent=0;
#ifdef VTO_VITA
    int f=sceIoOpen(path,SCE_O_RDONLY,0);if(f<0){*absent=f==(int)0x80010002;return p;}int n=sceIoRead(f,b,sizeof(b));if(sceIoClose(f)<0||n<0)return p;
#else
    int f=open(path,O_RDONLY|O_NOFOLLOW);if(f<0){*absent=errno==ENOENT;return p;}ssize_t n=read(f,b,sizeof(b));if(close(f)||n<0)return p;
#endif
    return vto_policy_parse(b,(size_t)n);
}
static int policy_slots(const char *root,const char *title,char *dir,char *a,char *b,VtoPolicy *x,VtoPolicy *y){if(!parent(dir,root,title)||!join(a,dir,"policy.a")||!join(b,dir,"policy.b"))return 0;int m,n;*x=policy_read(a,&m);*y=policy_read(b,&n);return x->valid||y->valid||(m&&n);}
static VtpRecord read_prefs(const char *dir,const char *name){char path[CAP];VtpRecord p={0};if(!join(path,dir,name))return p;unsigned char b[VTP_BYTES+1];FILE *f=fopen(path,"rb");if(!f)return p;size_t n=fread(b,1,sizeof(b),f);int ok=!ferror(f);fclose(f);return ok?vtp_parse(b,n):p;}
int vou_policy_get(const char *root,const char *title,unsigned *mode,unsigned *fuzzy){char dir[CAP],a[CAP],b[CAP];VtoPolicy x,y;if(!mode||!fuzzy||!policy_slots(root,title,dir,a,b,&x,&y))return 0;VtoPolicy p=vto_policy_latest(x,y);*mode=p.valid?p.mode:1;*fuzzy=p.valid?p.fuzzy:0;VtpRecord prefs=vtp_latest(read_prefs(dir,"prefs.a"),read_prefs(dir,"prefs.b"));if(prefs.valid)*fuzzy=vtp_effective_fuzzy(prefs.fields,p.gen,*fuzzy);return 1;}
int vou_policy_set(const char *root,const char *title,unsigned mode,unsigned fuzzy){char dir[CAP],a[CAP],b[CAP];VtoPolicy x,y;if(mode>3||!vto_fuzzy_setting_valid(fuzzy)||!vou_make_dirs(root)||!policy_slots(root,title,dir,a,b,&x,&y))return 0;VtoPolicy p=vto_policy_latest(x,y);if(p.gen==UINT32_MAX)return 0;
#ifdef VTO_VITA
    SceIoStat st;int rc=sceIoGetstat(dir,&st);if(rc==(int)0x80010002){if(sceIoMkdir(dir,0777)<0)return 0;}else if(rc<0||!SCE_S_ISDIR(st.st_mode))return 0;
#else
    struct stat st;if(lstat(dir,&st)){if(errno!=ENOENT||mkdir(dir,0700))return 0;}else if(!S_ISDIR(st.st_mode))return 0;
#endif
    const char *target=!x.valid||(y.valid&&x.gen<=y.gen)?a:b;unsigned char data[16];if(!vto_policy_encode(data,p.gen+1,mode,fuzzy))return 0;
#ifdef VTO_VITA
    int fd=sceIoOpen(target,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);if(fd<0)return 0;int ok=sceIoWrite(fd,data,sizeof(data))==(int)sizeof(data)&&sceIoSyncByFd(fd,0)>=0;if(sceIoClose(fd)<0)ok=0;
#else
    int fd=open(target,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);if(fd<0)return 0;int ok=write(fd,data,sizeof(data))==(ssize_t)sizeof(data)&&fsync(fd)==0;if(close(fd))ok=0;
#endif
    int absent;VtoPolicy check=policy_read(target,&absent);return ok&&check.valid&&check.gen==p.gen+1&&check.mode==mode&&check.fuzzy==fuzzy;
}
