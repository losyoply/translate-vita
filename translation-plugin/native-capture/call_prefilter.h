/* CALL-only prefix-aware admission. Keep the original raw buffer unchanged
 * for the pinned title filter and exact database match on the worker. */
#ifndef VT_CALL_PREFILTER_H
#define VT_CALL_PREFILTER_H
#include "call_filter_match.h"
#include "hook_place.h"

static inline int vt_call_ifengine(const VtCallFilters *f){
    if(!f||f->overflow)return 0;
    for(unsigned i=0;i<f->count;i++)switch(f->items[i].filter){
        case VJO_RF_IFENGINE: case VJO_RF_PCSG00448: case VJO_RF_PCSG00469:
        case VJO_RF_PCSG00853: case VJO_RF_PCSG00472: case VJO_RF_PCSG00766:
            return 1;
        default: break;
    }
    return 0;
}

/* Only observed, non-text presentation commands. Do not skip #Ruby or
 * #Name (they can carry real text). Limit work to a short prefix and require
 * numeric arguments and a closing bracket. Never scan arbitrary markup. */
static inline unsigned vt_call_if_prefix(const uint8_t *p,unsigned n){
    unsigned off=0;
    for(unsigned tag=0;tag<4u&&off<64u&&off<n;tag++){
        unsigned left=n-off,head=0;
        if(left>=7u&&!memcmp(p+off,"#Scale[",7u))head=7u;
        else break;
        unsigned i=off+head,digits=0,dots=0,frac=0;
        while(i<n&&i<64u){
            unsigned b=p[i];
            if(b>='0'&&b<='9'){digits++;if(dots)frac++;}
            else if(b=='.'&&digits&&!dots)dots=1;
            else break;
            i++;
        }
        if(!digits||(dots&&!frac)||i>=n||i>=64u||p[i]!=']')break;
        off=i+1u;
    }
    return off;
}

static inline int vt_call_prefilter(const VtCallFilters *f,const uint8_t *p,unsigned n){
    if(vjo_place_text_prefilter(p,n))return 1;
    if(!p||!vt_call_ifengine(f))return 0;
    unsigned off=vt_call_if_prefix(p,n);
    return off&&off<n&&vjo_place_text_prefilter(p+off,n-off);
}
#endif
