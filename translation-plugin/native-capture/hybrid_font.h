#ifndef VTC_HYBRID_FONT_H
#define VTC_HYBRID_FONT_H
#include "hybrid_text.h"
/* Prototype compiled-in glyph table; later versions may use bounded on-disk
 * provider via broker. The renderer does not depend on either storage choice. */
int vth_font_read(void *,uint32_t,VthGlyph *);
#endif
