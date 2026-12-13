#ifndef VT_CALL_SOURCE_WATCH_H
#define VT_CALL_SOURCE_WATCH_H
#include <stdint.h>
#include <string.h>
/* Only resident, readable/writable, non-executable module data ranges.
 * A transient pointer from an observed copy is not permission to watch heap. */
typedef struct {uint32_t base,size;} VtwRange;
static inline unsigned vtw_bound(const VtwRange *ranges,unsigned count,uint32_t address,unsigned limit){
    if(!address||!limit)return 0;
    for(unsigned i=0;i<count;i++){
        uint32_t b=ranges[i].base,n=ranges[i].size;
        if(!b||!n||b>UINT32_MAX-n||address<b||address-b>=n)continue;
        unsigned remain=n-(address-b);return remain<limit?remain:limit;
    }
    return 0;
}
#define VTW_RAW 512u
typedef struct {uint32_t ptr;unsigned n,confirmed,offered;uint8_t raw[VTW_RAW];} VtwStable;
/* Two identical complete samples; never resubmit a stable buffer. A
 * partial/invalid read clears the confirmation, not other capture state. */
static inline int vtw_sample(VtwStable *s,uint32_t ptr,const uint8_t *raw,unsigned n){
    if(!ptr||!raw||!n||n>=VTW_RAW){s->ptr=0;s->n=0;s->confirmed=0;s->offered=0;return 0;}
    if(s->ptr!=ptr||s->n!=n||memcmp(s->raw,raw,n)){s->ptr=ptr;s->n=n;s->confirmed=0;s->offered=0;memcpy(s->raw,raw,n);return 1;}
    s->confirmed=1;return 2;
}
static inline int vtw_take(VtwStable *s,uint32_t ptr){
    if(!ptr||s->ptr!=ptr||!s->n||!s->confirmed||s->offered)return 0;
    s->offered=1;return 1;
}
#endif
