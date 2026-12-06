#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "scoped_vfs.h"
#include <sqlite3.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#ifdef VTO_BROKER_CLIENT
#include "broker_client.h"
#endif
#ifdef VTO_VITA
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/rng.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#endif
#define PCAP 768
typedef struct {sqlite3_file base;int fd,lock,write,main;char path[PCAP];} VFile;
static char root_path[PCAP],stage_path[PCAP],journal_path[PCAP];
static int last_io,opened,writer;
static VtoIoStats stats;
VtoIoStats vto_vfs_stats(void){return stats;}
uint64_t vto_vfs_now_us(void){
#ifdef VTO_VITA
    return sceKernelGetSystemTimeWide();
#else
    struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;
    return (uint64_t)t.tv_sec*1000000+(uint64_t)t.tv_nsec/1000;
#endif
}
int vto_vfs_last_io(void){return last_io;}
static int path_valid(const char *p){
    if(!p||!*p||strlen(p)>=PCAP||strchr(p,'\\')||strstr(p,"/../")||strstr(p,"/./")||strstr(p,"//"))return 0;
    size_t n=strlen(p);if(p[n-1]=='/'||(n>=3&&!strcmp(p+n-3,"/.."))||(n>=2&&!strcmp(p+n-2,"/.")))return 0;
#if defined(VTO_VITA)||defined(VTO_BROKER_CLIENT)
    return !strncmp(p,"ux0:",4)&&!strchr(p+4,':');
#else
    return p[0]=='/';
#endif
}
static int allowed(const char *p){size_t n=strlen(root_path);return n&&path_valid(p)&&!strncmp(p,root_path,n)&&p[n]=='/';}
static int writable(const char *p){return !strcmp(p,stage_path)||!strcmp(p,journal_path);}
int vto_vfs_readonly(const char *root){
    if(opened||!path_valid(root))return 0;
    strcpy(root_path,root);stage_path[0]=journal_path[0]=0;last_io=0;memset(&stats,0,sizeof(stats));return 1;
}
int vto_vfs_scope(const char *root,const char *stage){
    if(opened||!path_valid(root)||!path_valid(stage))return 0;
    size_t n=strlen(root);if(strncmp(stage,root,n)||stage[n]!='/'||strncmp(stage+n,"/index/",7)||!strstr(stage,"/.pending-")||strlen(stage)+8>=PCAP)return 0;
    strcpy(root_path,root);strcpy(stage_path,stage);snprintf(journal_path,sizeof(journal_path),"%s-journal",stage);last_io=0;memset(&stats,0,sizeof(stats));return 1;
}
/* Native operations record the raw platform error for the import dialog. */
static int fail(int raw,int rc){last_io=raw;return rc;}
static int file_kind(const char *p){
#ifdef VTO_BROKER_CLIENT
    return vtb_client_matches(p)?1:0;
#else
#ifdef VTO_VITA
    SceIoStat st;int r=sceIoGetstat(p,&st);if(r==(int)0x80010002)return 0;if(r<0){last_io=r;return -1;}return SCE_S_ISREG(st.st_mode)?1:-1;
#else
    struct stat st;if(lstat(p,&st)){if(errno==ENOENT)return 0;last_io=-errno;return -1;}return S_ISREG(st.st_mode)?1:-1;
#endif
#endif
}
static int close_file(sqlite3_file *f){VFile *v=(VFile*)f;int r;
#ifdef VTO_BROKER_CLIENT
    r=0;
#else
#ifdef VTO_VITA
    r=sceIoClose(v->fd);
#else
    r=close(v->fd);if(r<0)r=-errno;
#endif
#endif
    if(v->write&&v->main)writer=0;
    opened--;v->base.pMethods=0;return r<0?fail(r,SQLITE_IOERR_CLOSE):SQLITE_OK;
}
static int seek(VFile *v,sqlite3_int64 off){
#ifdef VTO_VITA
    SceOff r=sceIoLseek(v->fd,off,SCE_SEEK_SET);if(r!=off){last_io=(int)r;return 0;}
#else
    off_t r=lseek(v->fd,(off_t)off,SEEK_SET);if(r!=off){last_io=-errno;return 0;}
#endif
    return 1;
}
static int read_file(sqlite3_file *f,void *buf,int n,sqlite3_int64 off){VFile *v=(VFile*)f;
#ifdef VTO_BROKER_CLIENT
    if(n<0||off<0||!vtb_client_matches(v->path))return SQLITE_IOERR_READ;
    uint32_t size=vtb_client_size();unsigned avail=off<size?size-(uint32_t)off:0;if(avail>(unsigned)n)avail=(unsigned)n;
    if(avail){int rc=vtb_client_read(buf,avail,(uint32_t)off);stats.read_calls++;if(rc)return fail(rc,SQLITE_IOERR_READ);stats.read_bytes+=avail;}
    if(avail<(unsigned)n){memset((char*)buf+avail,0,(unsigned)n-avail);return SQLITE_IOERR_SHORT_READ;}return SQLITE_OK;
#else
    if(n<0||off<0||!seek(v,off))return SQLITE_IOERR_READ;
    int done=0;
    while(done<n){int r;
#ifdef VTO_VITA
        r=sceIoRead(v->fd,(char*)buf+done,n-done);
#else
        r=(int)read(v->fd,(char*)buf+done,(size_t)(n-done));if(r<0)r=-errno;
#endif
        stats.read_calls++;if(r>0)stats.read_bytes+=(uint64_t)r;
        if(r<0)return fail(r,SQLITE_IOERR_READ);
        if(!r){memset((char*)buf+done,0,(size_t)(n-done));return SQLITE_IOERR_SHORT_READ;}
        done+=r;
    }return SQLITE_OK;
#endif
}
static int write_file(sqlite3_file *f,const void *buf,int n,sqlite3_int64 off){VFile *v=(VFile*)f;if(!v->write||n<0||off<0||!seek(v,off))return SQLITE_IOERR_WRITE;int done=0;
    while(done<n){int r;
#ifdef VTO_VITA
        r=sceIoWrite(v->fd,(const char*)buf+done,n-done);
#else
        r=(int)write(v->fd,(const char*)buf+done,(size_t)(n-done));if(r<0)r=-errno;
#endif
        stats.write_calls++;if(r>0)stats.write_bytes+=(uint64_t)r;
        if(r<=0)return fail(r,SQLITE_IOERR_WRITE);
        done+=r;
    }return SQLITE_OK;
}
static int truncate_file(sqlite3_file *f,sqlite3_int64 n){VFile *v=(VFile*)f;int r;if(!v->write||n<0)return SQLITE_IOERR_TRUNCATE;
#ifdef VTO_VITA
    SceIoStat st={0};st.st_size=n;r=sceIoChstatByFd(v->fd,&st,SCE_CST_SIZE);
#else
    r=ftruncate(v->fd,(off_t)n);if(r<0)r=-errno;
#endif
    return r<0?fail(r,SQLITE_IOERR_TRUNCATE):SQLITE_OK;
}
static int sync_file(sqlite3_file *f,int flags){VFile *v=(VFile*)f;int r;(void)flags;uint64_t t=vto_vfs_now_us();
#ifdef VTO_VITA
    r=sceIoSyncByFd(v->fd,0);
#else
    r=fsync(v->fd);if(r<0)r=-errno;
#endif
    stats.sync_calls++;stats.sync_us+=vto_vfs_now_us()-t;
    return r<0?fail(r,SQLITE_IOERR_FSYNC):SQLITE_OK;
}
/* Fast mode is disposable until a complete commit, explicit flush and
 * read-only verification. Never open or sync a source via this function. */
int vto_vfs_flush_stage(void){
    if(opened||!stage_path[0]||file_kind(stage_path)!=1)return 0;
    VFile f={0};
#ifdef VTO_VITA
    f.fd=sceIoOpen(stage_path,SCE_O_RDWR,0);
#else
    f.fd=open(stage_path,O_RDWR);if(f.fd<0)f.fd=-errno;
#endif
    if(f.fd<0){last_io=f.fd;return 0;}
    int ok=sync_file(&f.base,0)==SQLITE_OK;
#ifdef VTO_VITA
    int r=sceIoClose(f.fd);
#else
    int r=close(f.fd);if(r<0)r=-errno;
#endif
    if(r<0){last_io=r;ok=0;}return ok;
}
static int size_file(sqlite3_file *f,sqlite3_int64 *out){VFile *v=(VFile*)f;int r;
#ifdef VTO_BROKER_CLIENT
    (void)r;if(!vtb_client_matches(v->path))return SQLITE_IOERR_FSTAT;*out=vtb_client_size();return SQLITE_OK;
#else
#ifdef VTO_VITA
    SceIoStat st;r=sceIoGetstatByFd(v->fd,&st);
#else
    struct stat st;r=fstat(v->fd,&st);if(r<0)r=-errno;
#endif
    if(r<0)return fail(r,SQLITE_IOERR_FSTAT);
    *out=st.st_size;return SQLITE_OK;
#endif
}
/* One SQLite owner thread, one private staging writer. Immutable source
 * and published indexes are read-only. No external concurrent edits or
 * use of this VFS for system databases is supported. */
static int lock_file(sqlite3_file *f,int n){VFile *v=(VFile*)f;if(n>v->lock)v->lock=n;return SQLITE_OK;}
static int unlock_file(sqlite3_file *f,int n){((VFile*)f)->lock=n;return SQLITE_OK;}
static int reserved(sqlite3_file *f,int *r){*r=((VFile*)f)->lock>=SQLITE_LOCK_RESERVED;return SQLITE_OK;}
static int control(sqlite3_file *f,int op,void *p){if(op==SQLITE_FCNTL_LOCKSTATE){*(int*)p=((VFile*)f)->lock;return SQLITE_OK;}return SQLITE_NOTFOUND;}
static int sector(sqlite3_file *f){(void)f;return 4096;}
static int characteristics(sqlite3_file *f){(void)f;
#ifdef VTO_BROKER_CLIENT
    return SQLITE_IOCAP_IMMUTABLE;
#else
    return 0;
#endif
}
static const sqlite3_io_methods methods={.iVersion=1,.xClose=close_file,.xRead=read_file,.xWrite=write_file,.xTruncate=truncate_file,.xSync=sync_file,.xFileSize=size_file,.xLock=lock_file,.xUnlock=unlock_file,.xCheckReservedLock=reserved,.xFileControl=control,.xSectorSize=sector,.xDeviceCharacteristics=characteristics};
static int open_file(sqlite3_vfs *vfs,const char *p,sqlite3_file *f,int flags,int *out){
    (void)vfs;VFile *v=(VFile*)f;memset(v,0,sizeof(*v));
    int main=(flags&SQLITE_OPEN_MAIN_DB)!=0,journal=(flags&SQLITE_OPEN_MAIN_JOURNAL)!=0,wr=(flags&SQLITE_OPEN_READWRITE)!=0;
    if(!allowed(p)||(!main&&!journal)||(wr&&!writable(p))||(journal&&strcmp(p,journal_path))||(wr&&main&&writer)||(flags&SQLITE_OPEN_DELETEONCLOSE))return SQLITE_CANTOPEN;
#ifdef VTO_BROKER_CLIENT
    if(wr||!main||opened||!vtb_client_matches(p))return SQLITE_CANTOPEN;
    v->fd=-1;
#else
    int k=file_kind(p);if(k<0||(!k&&!(wr&&(flags&SQLITE_OPEN_CREATE)))||(k&&(flags&SQLITE_OPEN_EXCLUSIVE)))return SQLITE_CANTOPEN;
#ifdef VTO_VITA
    int mode=wr?SCE_O_RDWR:SCE_O_RDONLY;if(!k)mode|=SCE_O_CREAT;
    v->fd=sceIoOpen(p,mode,0666);
#else
    int mode=wr?O_RDWR:O_RDONLY;if(!k)mode|=O_CREAT|O_EXCL;
    v->fd=open(p,mode,0600);if(v->fd<0)v->fd=-errno;
#endif
    if(v->fd<0)return fail(v->fd,SQLITE_CANTOPEN);
#endif
    strcpy(v->path,p);v->write=wr;v->main=main;v->base.pMethods=&methods;if(wr&&main)writer=1;opened++;
    if(out)*out=flags;
    return SQLITE_OK;
}
static int delete_file(sqlite3_vfs *vfs,const char *p,int sync_dir){(void)vfs;if(!allowed(p)||strcmp(p,journal_path))return SQLITE_IOERR_DELETE;int r;
    int k=file_kind(p);if(!k)return SQLITE_OK;if(k<0)return SQLITE_IOERR_DELETE;
#ifdef VTO_VITA
    r=sceIoRemove(p);if(r>=0&&sync_dir)r=sceIoSync("ux0:",0);
#else
    r=unlink(p);if(r<0)r=-errno;
    if(r>=0&&sync_dir){char parent[PCAP];strcpy(parent,p);*strrchr(parent,'/')=0;int fd=open(parent,O_RDONLY);if(fd<0)r=-errno;else{if(fsync(fd)<0)r=-errno;close(fd);}}
#endif
    return r<0?fail(r,SQLITE_IOERR_DELETE):SQLITE_OK;
}
static int access_file(sqlite3_vfs *vfs,const char *p,int flags,int *out){(void)vfs;*out=0;if(!allowed(p))return SQLITE_OK;int k=file_kind(p);if(k<0)return SQLITE_IOERR_ACCESS;*out=k&&(flags!=SQLITE_ACCESS_READWRITE||writable(p));return SQLITE_OK;}
static int full_path(sqlite3_vfs *vfs,const char *p,int n,char *out){(void)vfs;if(!allowed(p)||strlen(p)>=(size_t)n)return SQLITE_CANTOPEN;strcpy(out,p);return SQLITE_OK;}
static int random_bytes(sqlite3_vfs *vfs,int n,char *out){(void)vfs;
#ifdef VTO_VITA
    if(sceKernelGetRandomNumber(out,(SceSize)n)<0){memset(out,0,(size_t)n);return 0;}
#else
    arc4random_buf(out,(size_t)n);
#endif
    return n;
}
static int sleep_us(sqlite3_vfs *vfs,int n){(void)vfs;if(n<0)return 0;
#ifdef VTO_VITA
    sceKernelDelayThread((unsigned)n);
#else
    struct timespec t={n/1000000,(n%1000000)*1000L};nanosleep(&t,0);
#endif
    return n;
}
static int current_time(sqlite3_vfs *vfs,double *out){(void)vfs;*out=2440587.5+(double)time(0)/86400.0;return SQLITE_OK;}
static int last_error(sqlite3_vfs *vfs,int n,char *out){(void)vfs;if(n>0)snprintf(out,(size_t)n,"I/O %08X",(unsigned)last_io);return last_io;}
static sqlite3_vfs vita_vfs={.iVersion=1,.szOsFile=sizeof(VFile),.mxPathname=PCAP-1,.zName="vto-scoped",.xOpen=open_file,.xDelete=delete_file,.xAccess=access_file,.xFullPathname=full_path,.xRandomness=random_bytes,.xSleep=sleep_us,.xCurrentTime=current_time,.xGetLastError=last_error};
int sqlite3_os_init(void){return sqlite3_vfs_register(&vita_vfs,1);}
int sqlite3_os_end(void){return sqlite3_vfs_unregister(&vita_vfs);}
