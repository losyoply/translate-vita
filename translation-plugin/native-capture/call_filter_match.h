/* GPL-3.0. CALL-side reuse of the already validated Rubi title profile.
 * No arbitrary cross-title filters, hookfunc, offsets, or callback I/O. */
#ifndef VT_CALL_FILTER_MATCH_H
#define VT_CALL_FILTER_MATCH_H
#include "hybrid_hook.h"
#include "hook_profile.h"
#include "hook_text.h"
#include <string.h>
/* The pinned archive has at most four distinct filter/encoding pairs per
 * title. Fail closed if a future catalog exceeds this worker-side budget. */
#define VT_CALL_FILTER_MAX 4u
typedef struct {uint8_t filter,encoding;} VtCallFilter;
typedef struct {unsigned count,overflow;VtCallFilter items[VT_CALL_FILTER_MAX];} VtCallFilters;
static inline void vt_call_filter_add(VtCallFilters *f,unsigned filter,unsigned encoding){
    if(!filter||!vjo_luna_filter_known(filter))return;
    for(unsigned i=0;i<f->count;i++)
        if(f->items[i].filter==filter&&f->items[i].encoding==encoding)return;
    if(f->count==VT_CALL_FILTER_MAX){f->overflow=1;return;}
    f->items[f->count++]=(VtCallFilter){(uint8_t)filter,(uint8_t)encoding};
}
static inline VtCallFilters vt_call_filters(const VjoHookProfile *p){
    VtCallFilters f={0};
    if(!p)return f;
    /* Verified and ported Luna text filters are title-specific candidates.
     * Native version/NID/signature pins still govern native installation,
     * not a read-only text transform on a different game revision. */
    for(unsigned i=0;i<p->nv;i++)
        vt_call_filter_add(&f,p->verified[i].filter,p->verified[i].encoding);
    for(unsigned i=0;i<p->nl;i++)
        if(vjo_luna_ported(&p->luna[i]))
            vt_call_filter_add(&f,p->luna[i].filter,p->luna[i].encoding);
    if(f.overflow)f.count=0;
    return f;
}
static inline size_t vt_call_filter_match(const VtCallFilters *filters,const uint8_t *raw,
    unsigned n,unsigned encoding,char *out,size_t cap,VthCallMatch match,void *ctx){
    unsigned used=encoding;
    size_t k=vjo_hook_decode(encoding,raw,n,out,cap,&used);
    k=k?vjo_hook_clean(out,k):0;
    size_t hit=k?match(ctx,out,k):0;
    if(hit==VTH_CALL_REJECT||hit>=cap)return 0;
    if(hit||!filters||!filters->count||filters->overflow)return hit;
    /* Exact/normal/layout lookup failed. Decode the original raw bytes
     * for every candidate (literal commands are significant). Only an
     * unambiguous common successful key may become a CALL proof. */
    char chosen[VTH_CAPTURE_CAP],initial[VTH_CAPTURE_CAP];
    size_t chosen_n=0;
    if(cap>sizeof(chosen))cap=sizeof(chosen);
    if(k>=cap)return 0;
    memcpy(initial,out,k);initial[k]=0;
    for(unsigned i=0;i<filters->count;i++){
        VtCallFilter f=filters->items[i];
        unsigned decode=used;
        if(used==VJO_HOOK_ENC_CP932&&f.encoding==VJO_HOOK_ENC_CP932_A0)
            decode=VJO_HOOK_ENC_CP932_A0;
        k=vjo_luna_text_filter(0,f.filter,f.encoding,raw,n,decode,out,cap);
        k=k?vjo_hook_clean(out,k):0;
        if(!k||k>=cap||!strcmp(initial,out))continue;
        hit=match(ctx,out,k);
        if(hit==VTH_CALL_REJECT||hit>=cap)return 0;
        if(!hit)continue;
        if(chosen_n&&(chosen_n!=hit||memcmp(chosen,out,hit)))return 0;
        chosen_n=hit;memcpy(chosen,out,hit);chosen[hit]=0;
    }
    if(chosen_n)memcpy(out,chosen,chosen_n+1);
    return chosen_n;
}
#endif
