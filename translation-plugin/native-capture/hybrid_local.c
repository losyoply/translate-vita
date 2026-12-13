#include "hybrid_local.h"
#include "hybrid_hook.h"
#include <string.h>

size_t vth_local_call_match(VtoGameLookup *g,char *key,size_t n){
    if(!g||g->state!=VTO_GAME_READY||!g->worker.ready||!key||!n||
       n>VTO_SERVICE_KEY||!vto_utf8(key,n))return 0;
    size_t matched=0,resolved=0;
    int rc=vto_lookup_layout(&g->worker.db,key,n,g->worker.out,sizeof(g->worker.out),&matched,key,&resolved);
    memset(g->worker.out,0,sizeof(g->worker.out));
    if(rc!=VTO_EXACT&&rc!=VTO_MISS)return VTH_CALL_REJECT;
    return rc==VTO_EXACT&&matched>0?resolved:0;
}

VthStatus vth_local_query_cancel(VtoGameLookup *g,VthTicket t,const char *key,size_t n,VtcPrefs p,VthGlyphRead glyph,void *ctx,uint8_t *staging,size_t cap,VthBitmap *bitmap,VthRenderReport *report,VtoCancel cancel,void *cancel_ctx){
    if(bitmap)memset(bitmap,0,sizeof(*bitmap));
    if(report)memset(report,0,sizeof(*report));
    if(!g||g->state!=VTO_GAME_READY||!g->worker.ready||!g->worker.epoch||!vth_ticket_valid(t)||t.source!=VTH_HOOK||!key||!n||n>VTO_SERVICE_KEY||!vto_utf8(key,n)||!bitmap||!report)return VTH_FAILED;
    /* Reuse the existing single-owner VtoGameLookup buffers. The hybrid
     * controller assigns a new ticket for a manual repeat of the same line. */
    VtoRequest *q=&g->request;memset(q,0,sizeof(*q));q->abi=VTO_SERVICE_ABI;q->epoch=g->worker.epoch;q->sequence=t.id;q->length=(uint32_t)n;memcpy(q->key,key,n);
    VtoReply *r=&g->reply;
    int rc=vto_worker_query_cancel(&g->worker,q,r,cancel,cancel_ctx);
    if(rc<0)return VTH_CANCELLED;
    if(!rc||!vto_reply_valid(r)||r->epoch!=q->epoch||r->sequence!=t.id)return VTH_FAILED;
    g->queries++;
    if(r->status==VTO_REPLY_MISSING||r->status==VTO_REPLY_AMBIGUOUS)return VTH_MISSING;
    if(r->status!=VTO_REPLY_EXACT)return VTH_FAILED;
    return vth_text_render(r->text,r->length,p,glyph,ctx,staging,cap,bitmap,report)?VTH_OK:VTH_FAILED;
}
VthStatus vth_local_query(VtoGameLookup *g,VthTicket t,const char *key,size_t n,VtcPrefs p,VthGlyphRead glyph,void *ctx,uint8_t *staging,size_t cap,VthBitmap *bitmap,VthRenderReport *report){return vth_local_query_cancel(g,t,key,n,p,glyph,ctx,staging,cap,bitmap,report,0,0);}
