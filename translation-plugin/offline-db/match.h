/* Bounded, Unicode-aware conservative matching; never alter translations. */
#ifndef VTO_MATCH_H
#define VTO_MATCH_H
#include "text_limits.h"
#include <stdint.h>
#include <string.h>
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
/* Query-only fallback; never change the stored index or translation. */
static inline int vto_layout_space(const char *s,size_t n,size_t i){
    if(i>=n)return 0;
    if(s[i]==' '||s[i]=='\t'||s[i]=='\r'||s[i]=='\n')return 1;
    if(n-i>=3&&(unsigned char)s[i]==0xe3&&(unsigned char)s[i+1]==0x80&&(unsigned char)s[i+2]==0x80)return 3;
    return 0;
}
/* Query-only stripping of the two color tokens observed on PCSG00866.
 * Unknown tags and escaped ##Color remain literal. */
static inline size_t vto_strip_color(char *s,size_t n){
    size_t w=0;
    for(size_t i=0;i<n;){
        if(s[i]=='#'&&(i==0||s[i-1]!='#')){
            size_t k=0;
            if(n-i>=10&&!memcmp(s+i,"#Color[10]",10))k=10;
            else if(n-i>=9&&!memcmp(s+i,"#Color[7]",9))k=9;
            if(k){i+=k;continue;}
        }
        s[w++]=s[i++];
    }
    s[w]=0;return w;
}
static inline size_t vto_unwrap(char *s,size_t n){
    n=vto_strip_color(s,n);
    size_t w=0;
    for(size_t i=0;i<n;){
        if(s[i]=='#'&&i+1<n&&s[i+1]=='n'&&(i==0||s[i-1]!='#')&&
           (i+2==n||vto_layout_space(s,n,i+2)||(unsigned char)s[i+2]>=0x80)){
            while(w&&((unsigned char)s[w-1]==' '||s[w-1]=='\t'||s[w-1]=='\r'||s[w-1]=='\n'))w--;
            if(w>=3&&vto_layout_space(s,w,w-3)==3)w-=3;
            i+=2;int k;while((k=vto_layout_space(s,n,i))!=0)i+=(size_t)k;
        }else s[w++]=s[i++];
    }
    s[w]=0;return w;
}
static inline int vto_cjk_layout(uint32_t c){
    return (c>=0x3001&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff)||
           (c>=0xf900&&c<=0xfaff)||(c>=0xff01&&c<=0xff60)||
           (c>=0xff61&&c<=0xff9f)||(c>=0x20000&&c<=0x2ffff)||
           c==0x2026||c==0x2014||c==0x2015;
}
/* Drop whitespace only between CJK text/punctuation. Keep Latin word
 * separators, unknown tags, and the original key for fuzzy matching. */
static inline size_t vto_compact_layout(char *s,size_t n){
    size_t i=0,w=0;uint32_t prev=0;
    while(i<n){
        size_t start=i;int k=vto_layout_space(s,n,i);
        if(k){
            do{i+=(size_t)k;}while((k=vto_layout_space(s,n,i))!=0);
            size_t p=i;uint32_t next=i<n?vto_cp(s,n,&p):0;
            if(vto_cjk_layout(prev)&&vto_cjk_layout(next))continue;
            memmove(s+w,s+start,i-start);w+=i-start;prev=0;continue;
        }
        prev=vto_cp(s,n,&i);memmove(s+w,s+start,i-start);w+=i-start;
    }
    s[w]=0;return w;
}
/* Same unit-cost normalized Levenshtein metric as LunaTranslator/RapidFuzz,
 * independently implemented in C. Decode Unicode, not UTF-8 bytes. */
static inline unsigned vto_codepoints(const char *s,size_t n,uint32_t out[VTO_KEY_MAX]){
    if(n>VTO_KEY_MAX||!vto_utf8(s,n))return 0;
    unsigned k=0;for(size_t i=0;i<n;)out[k++]=vto_cp(s,n,&i);return k;
}
static inline unsigned vto_min(unsigned a,unsigned b){return a<b?a:b;}
static inline unsigned vto_max(unsigned a,unsigned b){return a>b?a:b;}
/* A conservative multiset bound: one edit can repair at most one missing
 * or extra character. Hash collisions only INCREASE overlap, so rejecting
 * on this bound cannot discard a valid candidate. Fixed memory on Vita. */
#define VTO_FREQ_BUCKETS 128u
static inline unsigned vto_freq_bucket(uint32_t cp){return (unsigned)((cp^(cp>>7)^(cp>>14))&(VTO_FREQ_BUCKETS-1u));}
static inline void vto_freq_init(uint16_t h[VTO_FREQ_BUCKETS],const uint32_t *q,unsigned n){
    memset(h,0,VTO_FREQ_BUCKETS*sizeof(*h));
    for(unsigned i=0;i<n;i++)h[vto_freq_bucket(q[i])]++;
}
static inline int vto_freq_possible(const uint16_t h[VTO_FREQ_BUCKETS],unsigned qn,const uint32_t *c,unsigned cn,unsigned cutoff){
    unsigned den=vto_max(qn,cn);if(cutoff>=den)return 1;
    unsigned need=den-cutoff;if(need>vto_min(qn,cn))return 0;
    uint16_t remain[VTO_FREQ_BUCKETS];memcpy(remain,h,sizeof(remain));
    unsigned overlap=0;
    for(unsigned i=0;i<cn;i++){
        unsigned k=vto_freq_bucket(c[i]);if(remain[k]){remain[k]--;if(++overlap>=need)return 1;}
        if(overlap+cn-i-1<need)return 0;
    }
    return 0;
}
/* Myers single-word Levenshtein. Use a native 32-bit word for ARMv7;
 * build exact Unicode character masks once per query, not per candidate.
 * The hash table resolves collisions by comparing the original codepoint. */
#define VTO_WORD_SLOTS 64u
typedef struct {uint32_t cp[VTO_WORD_SLOTS],mask[VTO_WORD_SLOTS];unsigned n;} VtoWordPattern;
static inline unsigned vto_word_slot(const VtoWordPattern *p,uint32_t cp){
    unsigned i=vto_freq_bucket(cp)&(VTO_WORD_SLOTS-1u);
    while(p->mask[i]&&p->cp[i]!=cp)i=(i+1u)&(VTO_WORD_SLOTS-1u);
    return i;
}
static inline void vto_word_init(VtoWordPattern *p,const uint32_t *q,unsigned n){
    memset(p,0,sizeof(*p));if(!n||n>32)return;p->n=n;
    for(unsigned i=0;i<n;i++){unsigned k=vto_word_slot(p,q[i]);p->cp[k]=q[i];p->mask[k]|=UINT32_C(1)<<i;}
}
static inline unsigned vto_word_edit(const VtoWordPattern *p,const uint32_t *c,unsigned cn,unsigned cutoff,uint32_t *budget){
    if(vto_max(p->n,cn)-vto_min(p->n,cn)>cutoff)return cutoff+1;
    if(*budget<cn)return UINT32_MAX;
    *budget-=cn;
    uint32_t pv=UINT32_MAX,mv=0,top=UINT32_C(1)<<(p->n-1);unsigned score=p->n;
    for(unsigned j=0;j<cn;j++){
        uint32_t eq=p->mask[vto_word_slot(p,c[j])],xv=eq|mv,xh=(((eq&pv)+pv)^pv)|eq;
        uint32_t ph=mv|~(xh|pv),mh=pv&xh;
        if(ph&top)score++;
        if(mh&top)score--;
        ph=(ph<<1)|1u;mh<<=1;pv=mh|~(xv|ph);mv=ph&xv;
        /* Each remaining character can reduce distance by at most one. */
        if(score>cutoff+cn-j-1)return cutoff+1;
    }
    return score;
}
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
