#include "service_worker.h"
#include <string.h>
void vto_worker_close(VtoWorker *w){if(w){vto_close(&w->db);memset(w,0,sizeof(*w));}}
int vto_worker_bind(VtoWorker *w,const char *path,const char *title,uint32_t epoch){
    if(!w)return VTO_INVALID;
    vto_worker_close(w);
    if(!epoch)return VTO_INVALID;
    w->epoch=epoch;
    int rc=vto_open(&w->db,path,title);w->ready=rc==VTO_EXACT;return rc;
}
int vto_worker_query(VtoWorker *w,const VtoRequest *q,VtoReply *r){
    if(!r)return 0;
    memset(r,0,sizeof(*r));
    /* Stale or malformed requests produce no reply and no DB access. */
    if(!w||!vto_request_valid(q)||q->epoch!=w->epoch)return 0;
    r->abi=VTO_SERVICE_ABI;r->epoch=q->epoch;r->sequence=q->sequence;r->status=VTO_REPLY_UNAVAILABLE;
    if(!w->ready)return 1;
    size_t n=0;int rc=vto_lookup_match(&w->db,q->key,q->length,w->out,sizeof(w->out),&n,(int)w->fuzzy);
    switch(rc){
    case VTO_EXACT:r->status=VTO_REPLY_EXACT;r->length=(uint32_t)n;memcpy(r->text,w->out,n);break;
    case VTO_MISS:r->status=VTO_REPLY_MISSING;break;
    case VTO_AMBIGUOUS:r->status=VTO_REPLY_AMBIGUOUS;break;
    case VTO_INVALID:r->status=VTO_REPLY_INVALID;break;
    case VTO_LIMIT:r->status=VTO_REPLY_LIMIT;break;
    default:break;
    }
    memset(w->out,0,sizeof(w->out));return 1;
}
