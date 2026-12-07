/* Bounded, Unicode-aware conservative matching; never alter translations. */
#ifndef VTO_MATCH_H
#define VTO_MATCH_H
#include "text_limits.h"
#include <stdint.h>
static inline uint32_t vto_cp(const char *s,size_t n,size_t *i){
    unsigned a=(unsigned char)s[(*i)++];if(a<128)return a;
    unsigned m=a<224?1:a<240?2:3;uint32_t cp=a&((1u<<(6-m))-1);
    while(m--&&*i<n)cp=(cp<<6)|((unsigned char)s[(*i)++]&63);
    return cp;
}
static inline unsigned vto_emit(char *out,uint32_t c){
    if(c<128){out[0]=(char)c;return 1;}if(c<2048){out[0]=(char)(192|(c>>6));out[1]=(char)(128|(c&63));return 2;}
    if(c<65536){out[0]=(char)(224|(c>>12));out[1]=(char)(128|((c>>6)&63));out[2]=(char)(128|(c&63));return 3;}
    out[0]=(char)(240|(c>>18));out[1]=(char)(128|((c>>12)&63));out[2]=(char)(128|((c>>6)&63));out[3]=(char)(128|(c&63));return 4;
}
static inline size_t vto_normalize(const char *s,size_t n,char out[VTO_KEY_MAX+1]){
    if(n>VTO_KEY_MAX||!vto_utf8(s,n))return 0;
    size_t k=0;int space=0;
    for(size_t i=0;i<n;){uint32_t c=vto_cp(s,n,&i);
        if(c==0x3000||c==32||c==9||c==10||c==13){space=k!=0;continue;}
        if(c>=0xff01&&c<=0xff5e)c-=0xfee0;
        if(space)out[k++]=' ';
        space=0;k+=vto_emit(out+k,c);
    }out[k]=0;return k;
}
/* Same unit-cost normalized Levenshtein metric as LunaTranslator/RapidFuzz,
 * independently implemented in C. Decode Unicode, not UTF-8 bytes. */
static inline unsigned vto_codepoints(const char *s,size_t n,uint32_t out[VTO_KEY_MAX]){
    if(n>VTO_KEY_MAX||!vto_utf8(s,n))return 0;
    unsigned k=0;for(size_t i=0;i<n;)out[k++]=vto_cp(s,n,&i);return k;
}
static inline unsigned vto_min(unsigned a,unsigned b){return a<b?a:b;}
static inline unsigned vto_max(unsigned a,unsigned b){return a>b?a:b;}
/* A banded DP with common prefix/suffix trimming. Return cutoff+1 if above
 * cutoff, or UINT32_MAX if the deterministic work budget is exhausted. */
static inline unsigned vto_edit(const uint32_t *a,unsigned an,const uint32_t *b,unsigned bn,unsigned cutoff,uint32_t *budget){
    while(an&&bn&&*a==*b){a++;b++;an--;bn--;}
    while(an&&bn&&a[an-1]==b[bn-1]){an--;bn--;}
    if(!an||!bn)return vto_max(an,bn);
    if(vto_max(an,bn)-vto_min(an,bn)>cutoff)return cutoff+1;
    uint16_t r1[VTO_KEY_MAX+1],r2[VTO_KEY_MAX+1],*prev=r1,*cur=r2;
    unsigned inf=cutoff+1,hi=vto_min(bn,cutoff);
    for(unsigned j=0;j<=hi;j++)prev[j]=(uint16_t)j;
    if(hi<bn)prev[hi+1]=(uint16_t)inf;
    for(unsigned i=1;i<=an;i++){
        unsigned lo=i>cutoff?i-cutoff:1;hi=vto_min(bn,i+cutoff);
        if(lo>hi)return inf;
        if(*budget<hi-lo+1)return UINT32_MAX;
        *budget-=hi-lo+1;
        cur[lo-1]=(uint16_t)(lo==1?vto_min(i,inf):inf);
        unsigned best=cur[lo-1];
        for(unsigned j=lo;j<=hi;j++){
            unsigned v=vto_min(prev[j]+1u,cur[j-1]+1u);
            v=vto_min(v,prev[j-1]+(a[i-1]!=b[j-1]));
            cur[j]=(uint16_t)vto_min(v,inf);best=vto_min(best,cur[j]);
        }
        if(hi<bn)cur[hi+1]=(uint16_t)inf;
        if(best>cutoff)return inf;
        uint16_t *tmp=prev;prev=cur;cur=tmp;
    }
    return prev[bn];
}
#endif
