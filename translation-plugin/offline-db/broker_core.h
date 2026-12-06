#ifndef VTO_BROKER_CORE_H
#define VTO_BROKER_CORE_H
#include "broker_protocol.h"
#ifdef VTB_CATALOG_TITLES
#include "hook_catalog.h"
#endif
typedef struct {int (*open)(const char *);int (*read)(int,void *,unsigned,uint32_t);int (*size)(int,uint32_t *);int (*close)(int);} VtbIo;
typedef struct {int fd,owner;uint32_t ticket,next,size,generation;char pack[20],title[10];} VtbState;
/* Only official native title IDs; never interpret a caller-supplied path. */
static inline int vtb_title_allowed(const char *s){
    if(!s||!s[0]||!s[1]||!s[2]||!s[3])return 0;
    if(!((s[0]=='P'&&s[1]=='C'&&s[2]=='S'&&s[3]>='A'&&s[3]<='Z')||
         (s[0]=='V'&&s[1]=='L'&&s[2]=='J'&&(s[3]=='M'||s[3]=='S')))){
#ifdef VTB_CATALOG_TITLES
        return vt_hook_extra_title(s);
#else
        return 0;
#endif
    }
    for(unsigned i=4;i<9;i++)if(s[i]<'0'||s[i]>'9')return 0;
    return s[9]==0;
}
void vtb_init(VtbState *);
void vtb_close(VtbState *,const VtbIo *);
void vtb_run(VtbState *,const VtbIo *,int pid,const VtbRequest *,VtbReply *);
void vtb_run_title(VtbState *,const VtbIo *,int pid,const char *trusted_title,const VtbRequest *,VtbReply *);
typedef int (*VtbPrefsWrite)(const char *fixed_path,const unsigned char *bytes,unsigned n);
void vtb_run_prefs(const VtbIo *,VtbPrefsWrite,const char *trusted_title,const VtbPrefsRequest *,VtbReply *);
#endif
