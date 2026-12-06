#include "broker_core.h"
#include "selection_record.h"
#include "policy_record.h"
#include "prefs_record.h"
#include <string.h>
#ifdef VTB_GENERIC
#include "hook_profile_file.h"
#endif
void vtb_init(VtbState *s){memset(s,0,sizeof(*s));s->fd=-1;}
void vtb_close(VtbState *s,const VtbIo *io){if(s->fd>=0)io->close(s->fd);s->fd=-1;s->owner=0;s->ticket=s->size=s->generation=0;memset(s->pack,0,sizeof(s->pack));memset(s->title,0,sizeof(s->title));}
static VtoSelection slot(const VtbIo *io,const char *path,int *rc){unsigned char b[33];VtoSelection empty={0};int fd=io->open(path);*rc=fd<0?fd:0;if(fd<0)return empty;int n=io->read(fd,b,sizeof(b),0);int cl=io->close(fd);if(n<0||cl<0){*rc=n<0?n:cl;return empty;}VtoSelection s=vto_selection_parse(b,(size_t)n);if(!s.valid)*rc=VTB_FORMAT;return s;}
static void describe(const VtbState *s,VtbReply *r){r->ticket=s->ticket;r->size=s->size;r->generation=s->generation;memcpy(r->pack,s->pack,sizeof(r->pack));}
#ifdef VTB_GENERIC
typedef struct {const VtbIo *io;int fd;} VtbProfileRead;
static int profile_read(void *ud,void *dst,unsigned n,uint32_t off){VtbProfileRead *p=ud;return p->io->read(p->fd,dst,n,off);}
#endif
void vtb_run_title(VtbState *s,const VtbIo *io,int pid,const char *title,const VtbRequest *q,VtbReply *r){
    memset(r,0,sizeof(*r));r->abi=VTB_ABI;r->status=VTB_INVALID;
    if(pid<=0||q->abi!=VTB_ABI)return;
    if(!vtb_title_allowed(title)){r->status=VTB_DENIED;return;}
#ifndef VTB_GENERIC
    if(strcmp(title,VTB_TITLE)){r->status=VTB_DENIED;return;}
#else
    if(q->op==VTB_PROFILE){
        if(q->ticket||q->offset||q->length)return;
        if(s->owner&&(s->owner!=pid||strcmp(s->title,title))){r->status=VTB_BUSY;return;}
        int fd=io->open(VTB_PROFILE_PATH);if(fd<0){r->status=VTB_IO;r->detail=fd;return;}
        VtbProfileRead p={io,fd};uint32_t size=0;int rc=io->size(fd,&size);
        int n=rc<0||size>8*1024*1024?-1:vjo_hook_profile_read(profile_read,&p,size,title,r->data,VTB_PAGE);
        int close=io->close(fd);
        if(n<=0||close<0){memset(r->data,0,sizeof(r->data));r->status=n==0&&close>=0?VTB_NO_SELECTION:VTB_FORMAT;return;}
        r->length=(uint32_t)n;r->status=0;return;
    }
    if(q->op==VTB_CUSTOM_PROFILE||q->op==VTB_SC3){
        if(q->ticket)return;
        if(s->owner&&(s->owner!=pid||strcmp(s->title,title))){r->status=VTB_BUSY;return;}
        const int custom=q->op==VTB_CUSTOM_PROFILE;
        if(custom?(q->offset||q->length):(!q->length||q->length>VTB_PAGE))return;
        char path[sizeof(VTB_HOOK_ROOT)+9+sizeof("custom/.vjhook")];
        size_t pos=sizeof(VTB_HOOK_ROOT)-1;memcpy(path,VTB_HOOK_ROOT,pos);
        if(custom){memcpy(path+pos,"custom/",7);pos+=7;}
        memcpy(path+pos,title,9);pos+=9;
        if(custom)memcpy(path+pos,".vjhook",sizeof(".vjhook"));else memcpy(path+pos,".sc3",sizeof(".sc3"));
        int fd=io->open(path);if(fd<0){r->status=fd==-2||fd==(int)0x80010002?VTB_NO_SELECTION:VTB_IO;r->detail=fd;return;}
        uint32_t size=0;int rc=io->size(fd,&size);unsigned n=custom?size:q->length;
        if(rc<0||!size||size>(custom?1024u:16384u)||q->offset>=size||n>size-q->offset||n>VTB_PAGE){io->close(fd);r->status=VTB_FORMAT;return;}
        rc=io->read(fd,r->data,n,q->offset);int close=io->close(fd);
        if(rc!=(int)n||close<0){memset(r->data,0,sizeof(r->data));r->status=VTB_IO;return;}
        r->size=size;r->length=n;r->status=0;return;
    }
    if(q->op==VTB_SFO){
        if(q->ticket||q->length||q->offset>VTB_SFO_GRO_APP)return;
        if(s->owner&&(s->owner!=pid||strcmp(s->title,title))){r->status=VTB_BUSY;return;}
        const char *roots[]={"ux0:app/","ux0:patch/","ur0:app/","gro0:app/"};
        char path[64];size_t n=strlen(roots[q->offset]);memcpy(path,roots[q->offset],n);memcpy(path+n,title,9);memcpy(path+n+9,"/sce_sys/param.sfo",sizeof("/sce_sys/param.sfo"));
        int fd=io->open(path);if(fd<0){r->status=VTB_IO;r->detail=fd;return;}
        uint32_t size=0;int rc=io->size(fd,&size);int got=rc<0||!size||size>VTB_PAGE?-1:io->read(fd,r->data,size,0);int close=io->close(fd);
        if(got<=0||(uint32_t)got!=size||close<0){memset(r->data,0,sizeof(r->data));r->status=VTB_FORMAT;return;}
        r->size=size;r->length=size;r->status=0;return;
    }
#endif
    char root[sizeof(VTB_ROOT)];memcpy(root,VTB_ROOT_PREFIX,sizeof(VTB_ROOT_PREFIX)-1);memcpy(root+sizeof(VTB_ROOT_PREFIX)-1,title,10);
#ifdef VTB_GENERIC
    if(q->op==VTB_POLICY){
        if(q->ticket||q->offset||q->length)return;
        if(s->owner&&(s->owner!=pid||strcmp(s->title,title))){r->status=VTB_BUSY;return;}
        VtoPolicy p[2]={{0},{0}};unsigned absent=0;char path[sizeof(root)+sizeof("/policy.a")];memcpy(path,root,sizeof(root)-1);memcpy(path+sizeof(root)-1,"/policy.a",sizeof("/policy.a"));
        for(unsigned i=0;i<2;i++){path[sizeof(root)-1+sizeof("/policy.a")-2]=(char)('a'+i);int fd=io->open(path);if(fd<0){if(fd==-2||fd==(int)0x80010002)absent++;continue;}unsigned char b[17];int n=io->read(fd,b,sizeof(b),0);if(io->close(fd)>=0&&n>0)p[i]=vto_policy_parse(b,(size_t)n);}
        VtoPolicy cur=vto_policy_latest(p[0],p[1]);if(!cur.valid&&absent!=2){r->status=VTB_FORMAT;return;}
        r->data[0]=(unsigned char)(cur.valid?cur.mode:1);r->data[1]=(unsigned char)(cur.valid?cur.fuzzy:0);r->generation=cur.gen;r->length=2;r->status=0;return;
    }
#endif
    if(q->op==VTB_OPEN||q->op==VTB_PROBE){
        int probe=q->op==VTB_PROBE;
        if(q->ticket||q->offset||q->length)return;
        if(s->owner&&(s->owner!=pid||strcmp(s->title,title))){r->status=VTB_BUSY;return;}
        if(probe){if(s->owner||s->fd>=0){r->status=VTB_BUSY;return;}}
        else vtb_close(s,io);
        char selpath[sizeof(VTB_ROOT)+sizeof("/selection.a")];memcpy(selpath,root,sizeof(root)-1);memcpy(selpath+sizeof(root)-1,"/selection.a",sizeof("/selection.a"));
        VtoSelection a=slot(io,selpath,&r->slot_a);selpath[sizeof(root)-1+sizeof("/selection.a")-2]='b';
        VtoSelection b=slot(io,selpath,&r->slot_b),sel=vto_selection_latest(a,b);
        if(!sel.valid){
            r->status=VTB_NO_SELECTION;
            if(probe){int a_missing=r->slot_a==-2||r->slot_a==(int)0x80010002,b_missing=r->slot_b==-2||r->slot_b==(int)0x80010002;
                if(!a_missing||!b_missing)r->status=(r->slot_a==VTB_FORMAT||r->slot_b==VTB_FORMAT)?VTB_FORMAT:VTB_IO;}
            return;
        }
        char path[sizeof(VTB_ROOT)+1+17+sizeof("/index.sqlite")];memcpy(path,root,sizeof(root)-1);size_t n=sizeof(root)-1;path[n++]='/';memcpy(path+n,sel.id,17);n+=17;memcpy(path+n,"/index.sqlite",sizeof("/index.sqlite"));
        int fd=io->open(path);if(fd<0){r->status=VTB_IO;r->detail=fd;return;}
        uint32_t size=0;unsigned char h[100];int rc=io->size(fd,&size);
        if(rc>=0)rc=io->read(fd,h,sizeof(h),0);
        if(rc!=(int)sizeof(h)||size<4096||size>VTB_MAX_DB||size%4096||memcmp(h,"SQLite format 3\0",16)||h[16]!=16||h[17]||h[18]!=1||h[19]!=1){io->close(fd);r->status=rc<0?VTB_IO:VTB_FORMAT;r->detail=rc;return;}
        /* Preflight owns no session, ticket or persistent file handle. */
        if(probe){rc=io->close(fd);r->status=rc<0?VTB_IO:0;r->detail=rc<0?rc:0;return;}
        if(s->next==UINT32_MAX){io->close(fd);r->status=VTB_STALE;return;}
        s->fd=fd;s->owner=pid;s->ticket=++s->next;s->size=size;s->generation=sel.gen;memcpy(s->pack,sel.id,17);memcpy(s->title,title,10);describe(s,r);r->status=0;return;
    }
    if(s->fd<0||s->owner!=pid||strcmp(s->title,title)||!q->ticket||q->ticket!=s->ticket){r->status=VTB_STALE;return;}
    if(q->op==VTB_CLOSE){if(q->offset||q->length)return;vtb_close(s,io);r->status=0;return;}
    if(q->op!=VTB_READ||!q->length||q->length>VTB_PAGE||q->offset>s->size||q->length>s->size-q->offset)return;
    int rc=io->read(s->fd,r->data,q->length,q->offset);
    if(rc!=(int)q->length){memset(r->data,0,sizeof(r->data));r->status=VTB_IO;r->detail=rc;vtb_close(s,io);return;}
    describe(s,r);r->length=q->length;r->status=0;
}
void vtb_run(VtbState *s,const VtbIo *io,int pid,const VtbRequest *q,VtbReply *r){vtb_run_title(s,io,pid,VTB_TITLE,q,r);}
void vtb_run_prefs(const VtbIo *io,VtbPrefsWrite write,const char *title,const VtbPrefsRequest *q,VtbReply *r){
    memset(r,0,sizeof(*r));r->abi=VTB_ABI;r->status=VTB_INVALID;
    if(!vtb_title_allowed(title)||q->header.abi!=VTB_ABI||q->header.ticket||q->header.offset||q->header.length)return;
    unsigned op=q->header.op;if(op!=VTB_PREFS_GET&&op!=VTB_PREFS_SET)return;
    if(op==VTB_PREFS_SET&&(!write||!vtp_valid(q->fields)))return;
    char path[sizeof(VTB_ROOT)+sizeof("/prefs.a")];memcpy(path,VTB_ROOT_PREFIX,sizeof(VTB_ROOT_PREFIX)-1);memcpy(path+sizeof(VTB_ROOT_PREFIX)-1,title,9);memcpy(path+sizeof(VTB_ROOT)-1,"/prefs.a",sizeof("/prefs.a"));
    VtpRecord p[2]={{0},{0}};unsigned absent=0,empty=0,io_failed=0;unsigned char b[VTP_BYTES+1];
    for(unsigned i=0;i<2;i++){
        path[sizeof(VTB_ROOT)-1+sizeof("/prefs.a")-2]=(char)('a'+i);
        int fd=io->open(path);
        if(fd<0){if(fd==-2||fd==(int)0x80010002)absent++;else io_failed++;continue;}
        int n=io->read(fd,b,sizeof(b),0),cl=io->close(fd);
        if(n<0||cl<0){io_failed++;continue;}
        if(n==0)empty++;else p[i]=vtp_parse(b,(size_t)n);
    }
    VtpRecord old=vtp_latest(p[0],p[1]);
    if(op==VTB_PREFS_GET){if(!old.valid){r->status=io_failed?VTB_IO:absent+empty==2?VTB_NO_SELECTION:VTB_FORMAT;return;}vtp_encode(r->data,old.gen,old.fields);r->length=VTP_BYTES;r->status=0;return;}
    /* Only confirmed zero-length slots may be treated as an interrupted
     * first creation. Preserve other invalid records and never write after
     * an I/O error, which could hide a valid record. */
    if(io_failed){r->status=VTB_IO;return;}
    if(!old.valid&&absent+empty!=2){r->status=VTB_FORMAT;return;}
    if(old.valid&&!memcmp(old.fields,q->fields,sizeof(old.fields))){r->status=0;return;}
    if(old.gen==UINT32_MAX||!vtp_encode(b,old.gen+1,q->fields)){r->status=VTB_FORMAT;return;}
    path[sizeof(VTB_ROOT)-1+sizeof("/prefs.a")-2]=!p[0].valid||(p[1].valid&&p[0].gen<=p[1].gen)?'a':'b';
    if(write(path,b,VTP_BYTES)<0){r->status=VTB_IO;return;}
    int fd=io->open(path);if(fd<0){r->status=VTB_IO;return;}int n=io->read(fd,r->data,VTP_BYTES+1,0);int cl=io->close(fd);if(n!=VTP_BYTES||cl<0||memcmp(b,r->data,VTP_BYTES)){memset(r->data,0,sizeof(r->data));r->status=VTB_IO;return;}memset(r->data,0,sizeof(r->data));r->status=0;
}
