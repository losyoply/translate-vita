/* GPL-3.0. Worker-side selection of Rubi CALL snapshots only.
 * With no OCR oracle, distinct exact index hits provide conservative
 * evidence. Ties remain unselected. No title/address-specific rule. */
#ifndef VT_HYBRID_CALL_SELECT_H
#define VT_HYBRID_CALL_SELECT_H
#include "hook_stream.h"
#include <string.h>
/* Observed inline #n line-break command. Only try this variant after an
 * unchanged lookup misses. Do not strip names or unknown # commands. */
static inline int vt_call_space(const char *s,size_t n,size_t i){
    if(i>=n)return 0;
    if(s[i]==' '||s[i]=='\t'||s[i]=='\r'||s[i]=='\n')return 1;
    if(n-i>=3&&(unsigned char)s[i]==0xe3&&(unsigned char)s[i+1]==0x80&&(unsigned char)s[i+2]==0x80)return 3;
    return 0;
}
static inline size_t vt_call_unwrap(char *s,size_t n){
    size_t w=0;
    for(size_t i=0;i<n;){
        if(s[i]=='#'&&i+1<n&&s[i+1]=='n'&&(i==0||s[i-1]!='#')&&
           (i+2==n||vt_call_space(s,n,i+2)||(unsigned char)s[i+2]>=0x80)){
            while(w&&((unsigned char)s[w-1]==' '||s[w-1]=='\t'||s[w-1]=='\r'||s[w-1]=='\n'))w--;
            if(w>=3&&vt_call_space(s,w,w-3)==3)w-=3;
            i+=2;int k;while((k=vt_call_space(s,n,i))!=0)i+=(size_t)k;
        }else s[w++]=s[i++];
    }
    s[w]=0;return w;
}
#define VT_CALL_KIND 2u
#define VT_CALL_SLOTS 12u
#define VT_CALL_PROOF 3u
typedef struct {uint32_t key,seq,proof[VT_CALL_PROOF];unsigned count;} VtCallEvidence;
typedef struct {VtCallEvidence slot[VT_CALL_SLOTS];uint32_t selected;} VtCallLearning;
typedef struct {uint32_t key,seq,hash;unsigned qualified;} VtCallCandidate;
static inline int vt_call_new(VtCallEvidence *e,uint32_t key,uint32_t seq){
    if(!key||!seq)return 0;
    if(e->key!=key){*e=(VtCallEvidence){0};e->key=key;}
    if(e->seq&&(int32_t)(seq-e->seq)<=0)return 0;
    e->seq=seq;return 1;
}
static inline void vt_call_prove(VtCallEvidence *e,uint32_t hash){
    if(!hash||e->count>=VT_CALL_PROOF)return;
    for(unsigned i=0;i<e->count;i++)if(e->proof[i]==hash)return;
    e->proof[e->count++]=hash;
}
static inline uint32_t vt_call_choose(VtCallLearning *l){
    if(l->selected)return l->selected;
    unsigned best=0,ties=0;uint32_t key=0;
    for(unsigned i=0;i<VT_CALL_SLOTS;i++){
        const VtCallEvidence *e=&l->slot[i];
        if(e->count>best){best=e->count;key=e->key;ties=1;}
        else if(e->count==best&&best)ties++;
    }
    if(best==VT_CALL_PROOF&&ties==1)l->selected=key;
    return l->selected;
}
/* Fresh exact hits only. A previously qualified alternate may take over
 * when the preferred caller has no new exact hit. Equivalent text from
 * two callers is not ambiguous; conflicting alternate texts are. */
static inline int vt_call_pick(const VtCallCandidate *c,unsigned count,uint32_t preferred,uint32_t seen){
    int best=-1,primary=-1,conflict=0;
    for(unsigned i=0;i<count;i++){
        if(!c[i].qualified||!c[i].key||!c[i].seq||!c[i].hash||
           (seen&&(int32_t)(c[i].seq-seen)<=0))continue;
        if(c[i].key==preferred){primary=(int)i;continue;}
        if(best<0)best=(int)i;
        else if(c[i].hash!=c[best].hash)conflict=1;
        else if((int32_t)(c[i].seq-c[best].seq)>0)best=(int)i;
    }
    if(primary>=0)return primary;
    return conflict?-1:best;
}
static inline int vt_call_latest(VjoStreamSlot *slots,unsigned count,uint32_t base,
                                 uint32_t caller,uint32_t seen,VjoStreamSnap *out){
    if(!slots||!out||!caller)return 0;
    VjoStreamSnap best={0},s;
    for(unsigned i=0;i<count;i++){
        if(!vjo_stream_read(&slots[i],i+1,base,&s)||s.kind!=VT_CALL_KIND||
           s.key!=caller||!s.seq||!s.n||s.n>VJO_STREAM_RAW||
           (seen&&(int32_t)(s.seq-seen)<=0))continue;
        if(!best.seq||(int32_t)(s.seq-best.seq)>0)best=s;
    }
    if(!best.seq)return 0;
    *out=best;return 1;
}
#endif
