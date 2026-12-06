#include "hybrid_text.h"
#include "../offline-db/text_limits.h"
#include <string.h>

typedef struct {unsigned w,h,font,stride,step,lines,page,line,x;size_t page_bytes;uint8_t *dst;} Canvas;
static uint32_t next_cp(const unsigned char *s,size_t *pos){
    uint32_t c=s[(*pos)++];unsigned n=0;if(c<0x80)return c;
    if(c<0xe0){c&=31;n=1;}else if(c<0xf0){c&=15;n=2;}else{c&=7;n=3;}
    while(n--)c=(c<<6)|(s[(*pos)++]&63u);
    return c;
}
static void box_glyph(VthGlyph *g){g->width=16;for(unsigned y=0;y<16;y++)g->rows[y]=(y==1||y==14)?0x7ffe:(y>1&&y<14?0x4002:0);}
static int glyph(VthGlyphRead read,void *ctx,uint32_t cp,VthGlyph *g,VthRenderReport *r){
    memset(g,0,sizeof(*g));int rc=read(ctx,cp,g);if(rc<0)return 0;
    if(!rc){box_glyph(g);r->missing++;}else if(rc!=1||(g->width!=8&&g->width!=16))return 0;
    return 1;
}
static void pixel(Canvas *c,unsigned x,unsigned y,int on){
    if(x>=c->w||y>=c->h||c->page>=VTC_PANEL_PAGES)return;
    uint8_t *p=c->dst+c->page*c->page_bytes+y*c->stride+x/8;
    uint8_t mask=(uint8_t)(0x80u>>(x%8));if(on)*p|=mask;else *p&=(uint8_t)~mask;
}
static unsigned advance(unsigned size,unsigned width){return (size*width+15u)/16u;}
static void draw(Canvas *c,const VthGlyph *g,unsigned x,unsigned y,unsigned size){
    unsigned aw=advance(size,g->width);
    for(unsigned dy=0;dy<size;dy++)for(unsigned dx=0;dx<aw;dx++){
        unsigned sy=dy*16u/size,sx=dx*g->width/aw;
        if(g->rows[sy]&(0x8000u>>sx))pixel(c,x+dx,y+dy,1);
    }
}
static int next_line(Canvas *c,unsigned max_pages){
    c->x=12;if(++c->line<c->lines)return 1;
    c->line=0;if(c->page+1>=max_pages)return 0;c->page++;return 1;
}
static void heading(Canvas *c,unsigned pages,unsigned truncated){
    /* ASCII 3x5 digits at 2x scale; no font dependency for page indicator. */
    static const uint16_t digit[5]={0,0x2492,0x73e7,0x73cf,0x5bc9};
    for(unsigned p=0;p<pages;p++){c->page=p;
        for(unsigned i=0;i<2;i++){uint16_t v=digit[i?pages:p+1];for(unsigned y=0;y<5;y++)for(unsigned x=0;x<3;x++)if(v&(1u<<(14-y*3-x)))for(unsigned dy=0;dy<2;dy++)for(unsigned dx=0;dx<2;dx++)pixel(c,12+i*18+x*2+dx,12+y*2+dy,1);}
        for(unsigned j=0;j<9;j++)pixel(c,26-j/2,13+j,1);
        for(unsigned x=12;x<c->w-12;x++)pixel(c,x,30,1);
        /* Truncation marker in the header, never cut an already drawn glyph. */
        if(truncated)for(unsigned i=0;i<3;i++)for(unsigned dy=0;dy<3;dy++)for(unsigned dx=0;dx<3;dx++)pixel(c,48+i*6+dx,19+dy,1);
    }
}
int vth_text_render(const char *text,size_t n,VtcPrefs p,VthGlyphRead read,void *ctx,uint8_t *out,size_t cap,VthBitmap *bitmap,VthRenderReport *report){
    if(bitmap)memset(bitmap,0,sizeof(*bitmap));
    if(report)memset(report,0,sizeof(*report));
    if(!bitmap||!report||!read||!out||!prefs_valid(p)||n>VTO_TEXT_MAX||!vto_utf8(text,n))return 0;
    Canvas c={.w=p.pw,.h=p.ph,.font=p.font,.stride=p.pw/8,.step=p.font+8,.x=12,.dst=out};
    c.lines=(p.ph-44)/c.step;if(!c.lines)c.lines=1;c.page_bytes=(size_t)c.stride*c.h;
    /* Do not silently truncate merely because the staging buffer is undersized. */
    if(cap<c.page_bytes*VTC_PANEL_PAGES)return 0;
    memset(out,0,c.page_bytes*VTC_PANEL_PAGES);
    unsigned pages=1;VthGlyph g;
    for(size_t pos=0;pos<n;){uint32_t cp=next_cp((const unsigned char*)text,&pos);
        if(cp=='\r'||cp=='\n'){if(cp=='\r'&&pos<n&&text[pos]=='\n')pos++;if(pos==n)break;if(!next_line(&c,VTC_PANEL_PAGES)){report->truncated=1;break;}pages=c.page+1;continue;}
        if(cp=='\t')cp=' '; /* display tab as a space; original text remains unchanged */
        if(!glyph(read,ctx,cp,&g,report))return 0;
        unsigned aw=advance(c.font,g.width);
        if(c.x+aw>c.w-16){if(!next_line(&c,VTC_PANEL_PAGES)){report->truncated=1;break;}pages=c.page+1;}
        draw(&c,&g,c.x,34+c.line*c.step,c.font);c.x+=aw;report->glyphs++;
    }
    heading(&c,pages,report->truncated);
    *bitmap=(VthBitmap){c.w,c.h,c.font,pages,c.page_bytes*pages};return 1;
}
