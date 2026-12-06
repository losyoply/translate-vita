/* Restricted user-supplied profile v1. No arbitrary filters, bytecode, code
 * injection, or unverified placement exemption. Uses Rubi's wire format. */
#ifndef VT_CUSTOM_PROFILE_H
#define VT_CUSTOM_PROFILE_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "hook_catalog.h"
static inline uint32_t vt_u16(const unsigned char *p){return p[0]|(uint32_t)p[1]<<8;}
static inline uint32_t vt_u32(const unsigned char *p){return vt_u16(p)|vt_u16(p+2)<<16;}
static inline unsigned vt_hex(unsigned c){return c>='0'&&c<='9'?c-'0':c-'a'+10;}
static inline int vt_profile_title(const char *t){if(!t||strlen(t)!=9)return 0;for(unsigned i=0;i<9;i++)if(!((t[i]>='A'&&t[i]<='Z')||(t[i]>='0'&&t[i]<='9')))return 0;return 1;}
static inline int vt_custom_valid(const unsigned char *p,unsigned n,const char *title){
    if(!p||!vt_profile_title(title)||n<109||n>1024||memcmp(p,"vjohook\1",8)||memcmp(p+8,title,9)||p[17]||p[18]||p[19]||vt_u32(p+52)!=n)return 0;
    const char *rev=VT_HOOK_REVISION;for(unsigned i=0;i<32;i++)if(p[20+i]!=(vt_hex(rev[i*2])<<4|vt_hex(rev[i*2+1])))return 0;
    unsigned nv=vt_u16(p+58);if(vt_u16(p+56)||!nv||nv>8||vt_u16(p+60)||vt_u16(p+62)||vt_u16(p+64)!=1||p[66]||p[67]||n!=73+36*nv||p[n-1])return 0;
    uint32_t checksum=2166136261u;for(unsigned i=72;i<n;i++)checksum=(checksum^p[i])*16777619u;if(checksum!=vt_u32(p+68))return 0;
    for(unsigned i=0;i<nv;i++){
        const unsigned char *x=p+72+36*i;uint32_t off=vt_u32(x+4),pad=vt_u32(x+8),ver=vt_u16(x+34);
        if(!vt_u32(x)||off>0x3ffffff0u||(x[12]>1)||(off&(x[12]?1u:3u))||x[13]>12||x[14]<1||x[14]>3||x[15]!=16||x[32]||x[33]>1||!ver||(pad>4096u&&pad<UINT32_MAX-4095u))return 0;
        for(unsigned k=0;k<4;k++)if(((ver>>(k*4))&15)>9)return 0;
        for(unsigned j=0;j<i;j++){uint32_t prior=vt_u32(p+72+36*j+4);if(off>=prior?off-prior<16:prior-off<16)return 0;}
    }
    return 1;
}
#endif
