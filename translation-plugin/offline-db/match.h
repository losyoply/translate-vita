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
static inline int vto_kana(uint32_t c){return (c>=0x3041&&c<=0x3096)||(c>=0x30a1&&c<=0x30fa);}
/* Require at least 12 codepoints and exactly one interior kana substitution.
 * Keep first six / last four intact; no numeric, Han, ASCII or punctuation
 * substitutions. A candidate is still not proof of identical meaning. */
static inline int vto_fuzzy_one(const char *a,size_t an,const char *b,size_t bn){
    if(!vto_utf8(a,an)||!vto_utf8(b,bn))return 0;
    size_t i=0,j=0;unsigned pos=0,changed=0,diff=0;
    while(i<an&&j<bn){uint32_t x=vto_cp(a,an,&i),y=vto_cp(b,bn,&j);if(x!=y){if(++changed>1||pos<6||!vto_kana(x)||!vto_kana(y))return 0;diff=pos;}pos++;}
    return i==an&&j==bn&&pos>=12&&changed==1&&pos-diff>4;
}
static inline size_t vto_match_prefix(const char *s,size_t n){size_t i=0;unsigned k=0;while(i<n&&k<6){vto_cp(s,n,&i);k++;}return k==6&&i<n?i:0;}
#endif
