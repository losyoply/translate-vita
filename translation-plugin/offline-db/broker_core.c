#include "broker_core.h"
#include "selection_record.h"
#include <string.h>
void vtb_init(VtbState *s){memset(s,0,sizeof(*s));s->fd=-1;}
void vtb_close(VtbState *s,const VtbIo *io){if(s->fd>=0)io->close(s->fd);s->fd=-1;s->owner=0;s->ticket=s->size=s->generation=0;memset(s->pack,0,sizeof(s->pack));}
static VtoSelection slot(const VtbIo *io,const char *path,int *rc){unsigned char b[33];VtoSelection empty={0};int fd=io->open(path);*rc=fd<0?fd:0;if(fd<0)return empty;int n=io->read(fd,b,sizeof(b),0);int cl=io->close(fd);if(n<0||cl<0){*rc=n<0?n:cl;return empty;}VtoSelection s=vto_selection_parse(b,(size_t)n);if(!s.valid)*rc=VTB_FORMAT;return s;}
static void describe(const VtbState *s,VtbReply *r){r->ticket=s->ticket;r->size=s->size;r->generation=s->generation;memcpy(r->pack,s->pack,sizeof(r->pack));}
void vtb_run(VtbState *s,const VtbIo *io,int pid,const VtbRequest *q,VtbReply *r){
    memset(r,0,sizeof(*r));r->abi=VTB_ABI;r->status=VTB_INVALID;
    if(pid<=0||q->abi!=VTB_ABI)return;
    if(q->op==VTB_OPEN){
        if(q->ticket||q->offset||q->length)return;
        if(s->owner&&s->owner!=pid){r->status=VTB_BUSY;return;}
        vtb_close(s,io);
        VtoSelection a=slot(io,VTB_ROOT "/selection.a",&r->slot_a),b=slot(io,VTB_ROOT "/selection.b",&r->slot_b),sel=vto_selection_latest(a,b);
        if(!sel.valid){r->status=VTB_NO_SELECTION;return;}
        char path[sizeof(VTB_ROOT)+1+17+sizeof("/index.sqlite")];memcpy(path,VTB_ROOT,sizeof(VTB_ROOT)-1);size_t n=sizeof(VTB_ROOT)-1;path[n++]='/';memcpy(path+n,sel.id,17);n+=17;memcpy(path+n,"/index.sqlite",sizeof("/index.sqlite"));
        int fd=io->open(path);if(fd<0){r->status=VTB_IO;r->detail=fd;return;}
        uint32_t size=0;unsigned char h[100];int rc=io->size(fd,&size);
        if(rc>=0)rc=io->read(fd,h,sizeof(h),0);
        if(rc!=(int)sizeof(h)||size<4096||size>VTB_MAX_DB||size%4096||memcmp(h,"SQLite format 3\0",16)||h[16]!=16||h[17]||h[18]!=1||h[19]!=1){io->close(fd);r->status=rc<0?VTB_IO:VTB_FORMAT;r->detail=rc;return;}
        if(s->next==UINT32_MAX){io->close(fd);r->status=VTB_STALE;return;}
        s->fd=fd;s->owner=pid;s->ticket=++s->next;s->size=size;s->generation=sel.gen;memcpy(s->pack,sel.id,17);describe(s,r);r->status=0;return;
    }
    if(s->fd<0||s->owner!=pid||!q->ticket||q->ticket!=s->ticket){r->status=VTB_STALE;return;}
    if(q->op==VTB_CLOSE){if(q->offset||q->length)return;vtb_close(s,io);r->status=0;return;}
    if(q->op!=VTB_READ||!q->length||q->length>VTB_PAGE||q->offset>s->size||q->length>s->size-q->offset)return;
    int rc=io->read(s->fd,r->data,q->length,q->offset);
    if(rc!=(int)q->length){memset(r->data,0,sizeof(r->data));r->status=VTB_IO;r->detail=rc;vtb_close(s,io);return;}
    describe(s,r);r->length=q->length;r->status=0;
}
