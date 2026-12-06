/* Manager-owned bounded rule files. Source files and all previous custom
 * rules are kept. A conflicting or interrupted transaction fails closed. */
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "rule_store.h"
#include "../hook-profiles/custom_profile.h"
#include <bearssl.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef VTO_VITA
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#else
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#endif
#define PATH 512
static int kind(const char *p){
#ifdef VTO_VITA
    SceIoStat s;int rc=sceIoGetstat(p,&s);if(rc==(int)0x80010002)return 0;if(rc<0)return -1;return SCE_S_ISREG(s.st_mode)?1:SCE_S_ISDIR(s.st_mode)?2:-1;
#else
    struct stat s;if(lstat(p,&s))return errno==ENOENT?0:-1;return S_ISREG(s.st_mode)?1:S_ISDIR(s.st_mode)?2:-1;
#endif
}
static int ensure(const char *p){int k=kind(p);if(k==2)return 1;if(k)return 0;
#ifdef VTO_VITA
    return sceIoMkdir(p,0777)>=0&&kind(p)==2;
#else
    return !mkdir(p,0700)&&kind(p)==2;
#endif
}
static int join(char *p,const char *root,const char *suffix){int n=snprintf(p,PATH,"%s/%s",root,suffix);return n>0&&n<PATH;}
static int dirs(const char *root){char p[PATH];return ensure(root)&&join(p,root,"hooks")&&ensure(p)&&join(p,root,"hooks/custom")&&ensure(p)&&join(p,root,"import")&&ensure(p);}
static int custom_path(char *p,const char *root,const char *title,int source){if(!vt_profile_title(title))return 0;int n=snprintf(p,PATH,"%s/%s/%s.vjhook",root,source?"import":"hooks/custom",title);return n>0&&n<PATH;}
static int read_all(const char *p,unsigned char *out,unsigned cap){int k=kind(p);if(!k)return 0;if(k!=1)return -1;
#ifdef VTO_VITA
    int fd=sceIoOpen(p,SCE_O_RDONLY,0);if(fd<0)return -1;unsigned n=0;int rc=0;
    while(n<cap){rc=sceIoRead(fd,out+n,cap-n);if(rc<=0)break;n+=(unsigned)rc;}int cl=sceIoClose(fd);
#else
    int fd=open(p,O_RDONLY|O_NOFOLLOW);if(fd<0)return -1;unsigned n=0;int rc=0;
    while(n<cap){rc=(int)read(fd,out+n,cap-n);if(rc<=0)break;n+=(unsigned)rc;}int cl=close(fd);
#endif
    return rc<0||cl<0||n==cap||!n?-1:(int)n;
}
static int write_new(const char *p,const unsigned char *data,unsigned n){if(kind(p)!=0)return 0;
#ifdef VTO_VITA
    int fd=sceIoOpen(p,SCE_O_WRONLY|SCE_O_CREAT,0666);if(fd<0)return 0;unsigned off=0;
    while(off<n){int k=sceIoWrite(fd,data+off,n-off);if(k<=0)break;off+=(unsigned)k;}int sync=sceIoSyncByFd(fd,0),cl=sceIoClose(fd);
#else
    int fd=open(p,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(fd<0)return 0;unsigned off=0;
    while(off<n){int k=(int)write(fd,data+off,n-off);if(k<=0)break;off+=(unsigned)k;}int sync=fsync(fd),cl=close(fd);
#endif
    return off==n&&sync>=0&&cl>=0;
}
static int move_new(const char *from,const char *to){if(kind(from)!=1||kind(to)!=0)return 0;
#ifdef VTO_VITA
    return sceIoRename(from,to)>=0;
#else
    return !rename(from,to);
#endif
}
static int same(const char *p,const unsigned char *data,unsigned n){unsigned char *check=malloc(n+1);if(!check)return 0;int rc=read_all(p,check,n+1);int ok=rc==(int)n&&!memcmp(data,check,n);free(check);return ok;}
static int archive_ok(const unsigned char *data,unsigned n){if(n!=VT_HOOK_ARCHIVE_BYTES)return 0;br_sha256_context h;unsigned char d[32];br_sha256_init(&h);br_sha256_update(&h,data,n);br_sha256_out(&h,d);return !memcmp(d,vt_hook_archive_sha256,32);}
int vou_rule_builtin_status(const char *root){char p[PATH];if(!join(p,root,"hooks/profiles.vjhp"))return -1;unsigned char *data=malloc(VT_HOOK_ARCHIVE_BYTES+1);if(!data)return -1;int n=read_all(p,data,VT_HOOK_ARCHIVE_BYTES+1);int rc=n==0?0:n>0&&archive_ok(data,(unsigned)n)?1:-1;free(data);return rc;}
int vou_rule_custom_status(const char *root,const char *title){char p[PATH];unsigned char data[1025];if(!custom_path(p,root,title,0))return -1;int n=read_all(p,data,sizeof(data));return n==0?0:n>0&&vt_custom_valid(data,(unsigned)n,title)?1:-1;}
int vou_rule_install_builtin(const char *root,const char *bundled){char p[PATH],stage[PATH];if(!dirs(root)||!join(p,root,"hooks/profiles.vjhp")||!join(stage,root,"hooks/profiles.vjhp.vt-new"))return 0;unsigned char *data=malloc(VT_HOOK_ARCHIVE_BYTES+1);if(!data)return 0;
    int n=read_all(bundled,data,VT_HOOK_ARCHIVE_BYTES+1),ok=0;if(n>0&&archive_ok(data,(unsigned)n)){
        if(kind(p)==1)ok=same(p,data,(unsigned)n); /* no blind overwrite of another revision */
        else if(kind(p)==0&&write_new(stage,data,(unsigned)n)&&same(stage,data,(unsigned)n)&&move_new(stage,p))ok=same(p,data,(unsigned)n);
    }free(data);return ok;
}
static int backup_name(char *p,const char *active,uint64_t nonce){int n=snprintf(p,PATH,"%s.%016llx.bak",active,(unsigned long long)nonce);return nonce&&n>0&&n<PATH;}
int vou_rule_import_custom(const char *root,const char *title,uint64_t nonce){char src[PATH],active[PATH],stage[PATH],bak[PATH];unsigned char data[1025];
    if(!custom_path(src,root,title,1)||!custom_path(active,root,title,0)||!backup_name(bak,active,nonce)||!dirs(root))return 0;
    int k=snprintf(stage,PATH,"%s.vt-new",active);if(k<=0||k>=PATH)return 0;
    int n=read_all(src,data,sizeof(data));if(n<=0||!vt_custom_valid(data,(unsigned)n,title))return 0;
    int old=kind(active);if(old==1&&same(active,data,(unsigned)n))return 1;
    if((old!=0&&old!=1)||kind(bak)!=0||!write_new(stage,data,(unsigned)n)||!same(stage,data,(unsigned)n))return 0;
    if(old==1&&!move_new(active,bak))return 0;
    if(!move_new(stage,active)){if(old==1&&kind(active)==0)move_new(bak,active);return 0;}
    return same(active,data,(unsigned)n);
}
int vou_rule_disable_custom(const char *root,const char *title,uint64_t nonce){char p[PATH],bak[PATH],stage[PATH];if(!custom_path(p,root,title,0)||!backup_name(bak,p,nonce))return 0;int n=snprintf(stage,PATH,"%s.vt-new",p);if(n<=0||n>=PATH||kind(stage)!=0)return 0;int k=kind(p);return k==0||(k==1&&move_new(p,bak));}
