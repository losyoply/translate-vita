#include "hybrid_font.h"
#include "hybrid_font_data.inc"
int vth_font_read(void *ctx,uint32_t cp,VthGlyph *g){
    (void)ctx;if(!g)return -1;
    for(unsigned i=0;i<sizeof(vth_ranges)/sizeof(vth_ranges[0]);i++){
        if(cp<vth_ranges[i].first)break;
        if(cp<=vth_ranges[i].last){const uint8_t *p=vth_glyphs[vth_ranges[i].index+cp-vth_ranges[i].first];
            if(!p[0])return 0;
            g->width=p[0];for(unsigned y=0;y<16;y++)g->rows[y]=(uint16_t)(((unsigned)p[1+y*2]<<8)|p[2+y*2]);return 1;}
    }return 0;
}
