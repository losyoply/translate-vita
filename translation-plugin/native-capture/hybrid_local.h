/* GPL-3.0. Local lookup/render adapter, called only by the Hook worker.
 * No AI/network code, framebuffer writes, or shared panel lock. */
#ifndef VTC_HYBRID_LOCAL_H
#define VTC_HYBRID_LOCAL_H
#include "hybrid_text.h"
#include "../offline-db/game_lookup.h"
/* Worker-only candidate gate. Exact/normalized matches only, regardless of
 * the user's fuzzy setting. Leaves the pending request/reply untouched. */
int vth_local_call_match(VtoGameLookup *,const char *,size_t);
VthStatus vth_local_query(VtoGameLookup *,VthTicket,const char *,size_t,VtcPrefs,VthGlyphRead,void *,uint8_t *,size_t,VthBitmap *,VthRenderReport *);
#endif
