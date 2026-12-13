#ifndef VT_PCSG00510_SOURCE_H
#define VT_PCSG00510_SOURCE_H
#include "call_source_watch.h"
#define VT510_CALLER 0x3464du
#define VT510_CONTEXT 0x34644u
static inline int vt510_identity(const char *title,unsigned ver,uint32_t nid,uint32_t size){return title&&!strcmp(title,"PCSG00510")&&ver==0x0100u&&nid==0xA5D54872u&&size==0xB063Cu;}
/* PCSG00510 01.00 / A5D54872 only. Runtime MOVW/MOVT immediate pair
 * at the recorded CALL return address references nearby resident data.
 * Candidate delta 0x1008 comes from two independently relocated R3/R4
 * live instruction snapshots and observed source arguments.
 * This is a bootstrap hypothesis, not a general instruction locator. */
static inline unsigned vtw_half(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static inline unsigned vtw_movimm(unsigned a,unsigned b){return ((a&15u)<<12)|((a&0x400u)<<1)|((b&0x7000u)>>4)|(b&255u);}
static inline uint32_t vtw_bootstrap(const uint8_t *p,unsigned n,const VtwRange *ranges,unsigned count,unsigned cap){
    static const uint8_t before[]={0x18,0x1c,0x51,0x46,0x60,0xf0,0x12,0xea};
    static const uint8_t after[]={0xd0,0xf8,0x00,0x80};
    if(!p||n<20||!cap||memcmp(p,before,8)||memcmp(p+16,after,4))return 0;
    unsigned a=vtw_half(p+8),b=vtw_half(p+10),c=vtw_half(p+12),d=vtw_half(p+14);
    if((a&0xfbf0u)!=0xf240u||(c&0xfbf0u)!=0xf2c0u||(b&0x8f00u)||(d&0x8f00u))return 0;
    uint32_t anchor=vtw_movimm(a,b)|((uint32_t)vtw_movimm(c,d)<<16);
    if(anchor<0x1008u)return 0;
    uint32_t ptr=anchor-0x1008u;
    for(unsigned i=0;i<count;i++)if(vtw_bound(ranges+i,1,ptr,cap)==cap&&vtw_bound(ranges+i,1,anchor,4)==4)return ptr;
    return 0;
}
#endif
