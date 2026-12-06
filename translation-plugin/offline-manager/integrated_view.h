#ifndef VT_INTEGRATED_VIEW_H
#define VT_INTEGRATED_VIEW_H
#include <stdint.h>
#include <psp2/pgf.h>
int vou_view_open(const char *title,const char *name,SceFontHandle shared_font,unsigned confirm,unsigned back);
int vou_view_active(void);
int vou_view_tick(void);
void vou_view_draw(uint32_t *buffer);
void vou_view_pad(unsigned press);
void vou_view_tap(int x,int y);
#endif
