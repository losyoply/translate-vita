/* GPL-3.0. Allocation-free UTF-8 -> existing opaque 1bpp panel format.
 * Worker-side only. Caller owns staging storage; publish only on success. */
#ifndef VTC_HYBRID_TEXT_H
#define VTC_HYBRID_TEXT_H
#include "hybrid_state.h"
typedef struct {uint8_t width;uint16_t rows[16];} VthGlyph;
/* 1 = glyph, 0 = absent (explicit replacement), -1 = provider error. */
typedef int (*VthGlyphRead)(void *,uint32_t,VthGlyph *);
typedef struct {unsigned missing,truncated,glyphs;} VthRenderReport;
int vth_text_render(const char *,size_t,VtcPrefs,VthGlyphRead,void *,uint8_t *,size_t,VthBitmap *,VthRenderReport *);
#endif
