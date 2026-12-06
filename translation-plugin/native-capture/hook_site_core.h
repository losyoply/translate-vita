/* Bounded site capture adapter; platform memory reads are injected. Rubi's
 * original decoder, special capture functions and filters remain upstream. */
#ifndef VT_HOOK_SITE_CORE_H
#define VT_HOOK_SITE_CORE_H
#include "hook_luna.h"
#include "hook_place.h"
#include "hook_sc3.h"
static inline int vt_addr_add(uint32_t a,int32_t b,uint32_t *out){int64_t n=(int64_t)a+b;if(n<=0||n>UINT32_MAX)return 0;*out=(uint32_t)n;return 1;}
static inline uint32_t vt_read_word(VjoHookRead rd,void *ud,uint32_t a){uint8_t w[4];if(!a||rd(ud,a,w,4,0)!=4)return 0;return w[0]|(uint32_t)w[1]<<8|(uint32_t)w[2]<<16|(uint32_t)w[3]<<24;}
static inline unsigned vt_terminated(const uint8_t *s,unsigned n,unsigned unit){return n>=unit&&!s[n-1]&&(unit==1||!s[n-2])?n-unit:0;}
typedef struct {VjoHookRead read;void *ud;} VtStrictRead;
static inline unsigned vt_strict_read(void *ud,uint32_t a,void *dst,unsigned max,unsigned unit){VtStrictRead *r=ud;unsigned n=r->read(r->ud,a,dst,max,unit);if(n>max)return 0;if((unit==1||unit==2)&&(!n||n<unit||((const uint8_t*)dst)[n-1]||(unit==2&&((const uint8_t*)dst)[n-2])))return 0;return n;}
static inline unsigned vt_site_capture(const VjoLunaSite *l,const VjoPlaceVerified *v,const uint32_t regs[16],VjoHookRead rd,void *ud,uint8_t *raw,unsigned cap,unsigned *enc){
    if(!regs||!rd||!raw||cap<4||!enc)return 0;
    if(!v){
        if(!l||!vjo_luna_ported(l))return 0;
        VtStrictRead r={rd,ud};unsigned n=vjo_luna_capture(l,regs,l->func==VJO_LUNA_NONE?vt_strict_read:rd,l->func==VJO_LUNA_NONE?(void*)&r:ud,raw,cap,enc);
        return n<cap?n:0;
    }
    uint32_t addr,count_at=0,cells_at=0,at;unsigned dialect=0;*enc=v->encoding;
    if(v->reg>15||!vt_addr_add(regs[v->reg],v->padding,&addr))return 0;
    if(vjo_place_sc3(v->read,&dialect)){unsigned n=rd(ud,addr,raw,cap,VJO_HOOK_READ_SPAN);return n<=cap?vjo_sc3_span(raw,n,dialect):0;}
    if(vjo_place_cells_layout(v->read,&count_at,&cells_at)){
        if(!vt_addr_add(addr,(int32_t)count_at,&at))return 0;
        uint32_t count=vt_read_word(rd,ud,at);if(!count||count>cap/2||!vt_addr_add(addr,(int32_t)cells_at,&at)||rd(ud,at,raw,count*2,0)!=count*2)return 0;
        return vjo_place_cells(raw,count);
    }
    if(v->read==VJO_PLACE_READ_DEREF)addr=vt_read_word(rd,ud,addr);else if(v->read!=VJO_PLACE_READ_STRING)return 0;
    if(!addr)return 0;
    unsigned unit=*enc==VJO_HOOK_ENC_UTF16LE?2u:1u,n=rd(ud,addr,raw,cap,unit);
    return n<=cap?vt_terminated(raw,n,unit):0;
}
#endif
