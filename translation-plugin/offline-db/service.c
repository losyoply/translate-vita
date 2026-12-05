#include "service.h"
#include "text_limits.h"
#include <string.h>

typedef char VtoKeyBound[(VTO_SERVICE_KEY==VTO_KEY_MAX)?1:-1];
typedef char VtoTextBound[(VTO_SERVICE_TEXT==VTO_TEXT_MAX)?1:-1];
int vto_request_valid(const VtoRequest *r){
    return r&&r->abi==VTO_SERVICE_ABI&&r->epoch&&r->sequence&&r->length<=VTO_SERVICE_KEY&&vto_utf8(r->key,r->length);
}
int vto_reply_valid(const VtoReply *r){
    if(!r||r->abi!=VTO_SERVICE_ABI||!r->epoch||!r->sequence||r->length>VTO_SERVICE_TEXT)return 0;
    if(r->status==VTO_REPLY_EXACT)return vto_utf8(r->text,r->length);
    return r->length==0&&(r->status==VTO_REPLY_MISSING||r->status==VTO_REPLY_AMBIGUOUS||r->status==VTO_REPLY_UNAVAILABLE||r->status==VTO_REPLY_INVALID||r->status==VTO_REPLY_LIMIT);
}
static void clear(VtoSession *s){s->pending=0;s->awaiting=0;s->available=0;memset(&s->shown,0,sizeof(s->shown));}
int vto_session_begin(VtoSession *s,uint32_t epoch){
    if(!s||!epoch)return 0;
    memset(s,0,sizeof(*s));s->epoch=epoch;s->enabled=1;return 1;
}
void vto_session_end(VtoSession *s){if(s)memset(s,0,sizeof(*s));}
static int advance(VtoSession *s){
    /* Refuse sequence wrap rather than accidentally accepting old replies. */
    if(s->sequence==UINT32_MAX){vto_session_end(s);return 0;}
    s->sequence++;s->current.sequence=s->sequence;return 1;
}
void vto_session_pause(VtoSession *s,int paused){
    if(!s||!s->enabled||s->paused==(unsigned)!!paused)return;
    s->paused=(unsigned)!!paused;
    /* Freeze displayed subtitle until next dialogue, but invalidate in-flight
     * results. Resuming schedules only the current line, not a backlog. */
    s->pending=0;s->awaiting=0;
    if(!advance(s))return;
    if(!s->paused&&s->current.length)s->pending=1;
}
int vto_session_dialogue(VtoSession *s,const char *k,size_t n){
    if(!s||!s->enabled)return 0;
    if(n>VTO_SERVICE_KEY||!vto_utf8(k,n)){
        clear(s);memset(&s->current,0,sizeof(s->current));advance(s);return -1;
    }
    if(s->current.length==n&&!memcmp(s->current.key,k,n))return 0;
    clear(s);memset(&s->current,0,sizeof(s->current));
    if(!advance(s))return -1;
    s->current.abi=VTO_SERVICE_ABI;s->current.epoch=s->epoch;s->current.length=(uint32_t)n;
    memcpy(s->current.key,k,n);s->pending=!s->paused;return 1;
}
int vto_session_manual(VtoSession *s){
    if(!s||!s->enabled||!s->current.length)return 0;
    clear(s);if(!advance(s))return 0;s->pending=1;return 1;
}
int vto_session_take(VtoSession *s,VtoRequest *r){
    if(!s||!r||!s->enabled||!s->pending||!vto_request_valid(&s->current))return 0;
    *r=s->current;s->pending=0;s->awaiting=1;return 1;
}
int vto_session_accept(VtoSession *s,const VtoReply *r){
    if(!s||!s->enabled||!vto_reply_valid(r)||r->epoch!=s->epoch||r->sequence!=s->sequence||
       !s->current.length||s->pending||!s->awaiting)return 0;
    s->shown=*r;s->available=1;s->awaiting=0;return 1;
}
