#ifndef VTC_TRIAL_PAINT_H
#define VTC_TRIAL_PAINT_H
#include "trial_status.h"
#include "manager_labels.h"
/* Caller owns a freshly validated mapped 960x544 framebuffer. This helper
 * is pure memory work and is also exercised on a padded host framebuffer. */
static inline void vtc_trial_paint(uint32_t *b,unsigned pitch,const VtcTrialView *v){
    if(!b||!v||pitch<960||pitch>2048)return;
    for(unsigned y=8;y<300;y++)for(unsigned x=8;x<888;x++)b[y*pitch+x]=0xff201810;
    for(unsigned r=0;r<VTC_TRIAL_ROWS;r++)for(unsigned i=0;i<VTC_TRIAL_COLS-1&&v->line[r][i];i++){
        unsigned c=(unsigned char)v->line[r][i];if(c<32||c>126)c='?';
        Label g=ml_ascii[c-32];unsigned x0=16+i*16,y0=14+r*28;
        if(x0+g.w>888||y0+g.h>300)break;
        for(unsigned y=0;y<g.h;y++)for(unsigned x=0;x<g.w;x++)
            if((g.bits[y*(g.w/8)+x/8]>>(7-x%8))&1u)b[(y0+y)*pitch+x0+x]=0xfff4f4f4;
    }
}
#endif
