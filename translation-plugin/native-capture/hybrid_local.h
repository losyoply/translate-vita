/* GPL-3.0. Local lookup/render adapter, called only by the Hook worker.
 * No AI/network code, framebuffer writes, or shared panel lock. */
#ifndef VTC_HYBRID_LOCAL_H
#define VTC_HYBRID_LOCAL_H
#include "hybrid_text.h"
#include "../offline-db/game_lookup.h"
/* Worker-only candidate gate. Exact/normalized/layout matches only, no fuzzy.
 * Key has n+1 bytes; resolves successful layout variant in place. */
size_t vth_local_call_match(VtoGameLookup *,char *,size_t);
VthStatus vth_local_query(VtoGameLookup *,VthTicket,const char *,size_t,VtcPrefs,VthGlyphRead,void *,uint8_t *,size_t,VthBitmap *,VthRenderReport *);
VthStatus vth_local_query_cancel(VtoGameLookup *,VthTicket,const char *,size_t,VtcPrefs,VthGlyphRead,void *,uint8_t *,size_t,VthBitmap *,VthRenderReport *,VtoCancel,void *);
#endif
