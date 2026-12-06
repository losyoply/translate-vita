#include "hybrid_font.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CAP (PREF_PAGE_BYTES*VTC_PANEL_PAGES)
static uint8_t guarded[CAP+2];
static char longtext[8192];
static uint8_t *pixels=guarded+1;
static VthBitmap b;
static VthRenderReport r;
static int at(unsigned page,unsigned x,unsigned y){return (pixels[page*(b.w/8)*b.h+y*(b.w/8)+x/8]>>(7-x%8))&1;}
static int render(const char *s,size_t n,VtcPrefs p){guarded[0]=0xa5;guarded[CAP+1]=0x5a;int ok=vth_text_render(s,n,p,vth_font_read,0,pixels,CAP,&b,&r);assert(guarded[0]==0xa5&&guarded[CAP+1]==0x5a);return ok;}
static void exact_glyph(uint32_t cp,unsigned x,unsigned y,unsigned size){VthGlyph g;assert(vth_font_read(0,cp,&g)==1);unsigned aw=(size*g.width+15)/16;unsigned ink=0;for(unsigned dy=0;dy<size;dy++)for(unsigned dx=0;dx<aw;dx++){unsigned want=!!(g.rows[dy*16/size]&(0x8000u>>(dx*g.width/aw)));assert(at(0,x+dx,y+dy)==(int)want);ink+=want;}assert(ink);}
static int fail_read(void *ctx,uint32_t cp,VthGlyph *g){(void)ctx;(void)cp;(void)g;return -1;}
static int bad_read(void *ctx,uint32_t cp,VthGlyph *g){(void)ctx;(void)cp;g->width=255;return 1;}
int main(void){
    VtcPrefs p=PREF_DEFAULT;p.font=16;
    const char *s="繁體中文測試：你好！かなカナABC";assert(render(s,strlen(s),p));assert(b.pages==1&&r.missing==0&&!r.truncated&&r.glyphs==17);exact_glyph(0x7e41,12,34,16);exact_glyph(0x9ad4,28,34,16);
    assert(render("A中",strlen("A中"),p));exact_glyph('A',12,34,16);exact_glyph(0x4e2d,20,34,16);
    p.font=36;assert(render("中",strlen("中"),p));exact_glyph(0x4e2d,12,34,36);
    p=(VtcPrefs){0,0,256,96,36,100,0,1,1};assert(render("甲\r\n乙\n丙\r丁",strlen("甲\r\n乙\n丙\r丁"),p)&&b.pages==4&&r.glyphs==4&&!r.truncated);
    assert(render("甲\n乙\n丙\n丁\n戊",strlen("甲\n乙\n丙\n丁\n戊"),p)&&b.pages==4&&r.truncated&&at(0,48,19));
    assert(render("𠮷",strlen("𠮷"),p)&&r.missing==1&&r.glyphs==1);
    memset(longtext,'A',sizeof(longtext));assert(render(longtext,sizeof(longtext),p)&&r.truncated&&b.pages==4);
    assert(!render("\xc0\x80",2,p)&&b.pages==0);assert(!render("\xe4\xb8",2,p));assert(!render("a\0b",3,p));assert(!render("",0,p));
    assert(!vth_text_render("A",1,p,vth_font_read,0,pixels,1,&b,&r));assert(!vth_text_render("A",1,p,fail_read,0,pixels,CAP,&b,&r)&&b.pages==0);assert(!vth_text_render("A",1,p,bad_read,0,pixels,CAP,&b,&r)&&b.pages==0);
    for(unsigned w=256;w<=896;w+=8)for(unsigned h=96;h<=256;h+=16)for(unsigned f=16;f<=36;f+=4){p=(VtcPrefs){0,0,w,h,f,100,0,1,1};assert(render(s,strlen(s),p));assert(b.bytes==(size_t)w/8*h*b.pages&&b.pages<=4&&!r.missing);}
    puts("native CJK: exact source pixels, mixed width, scaling, wrapping, CRLF, four-page bound, visible truncation, missing glyph, invalid input, 5346 geometry cases PASS");return 0;
}
