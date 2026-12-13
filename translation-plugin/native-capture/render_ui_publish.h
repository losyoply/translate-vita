#ifndef VT_RENDER_UI_PUBLISH_H
#define VT_RENDER_UI_PUBLISH_H
#include "render_ui_snapshot.h"

/* Three slots, one serialized producer (touch_lock), one serialized reader
 * (render_busy). State low 2 bits = published slot; bits 2-3 = reader pin+1
 * (0 means no pin). Producer never writes the published or pinned slot.
 * The reader pins with CAS BEFORE copying. No volatile struct races, no
 * seqlock with non-atomic payload, no waiting for the input thread. */
typedef struct {
    uint32_t state;
    VtcUiSnapshot slot[3];
} VtcUiPublication;

static inline void vt_ui_publish(VtcUiPublication *p,const VtcUiSnapshot *s){
    uint32_t state=__atomic_load_n(&p->state,__ATOMIC_ACQUIRE);
    unsigned current=state&3u,pin=(state>>2)&3u,target=0;
    while(target==current||target+1u==pin)target++;
    p->slot[target]=*s;
    /* Only the serialized producer can change the published index. XOR
     * changes exactly those bits, leaving any concurrent reader pin intact. */
    __atomic_fetch_xor(&p->state,current^target,__ATOMIC_ACQ_REL);
}

static inline int vt_ui_pin(VtcUiPublication *p,unsigned *slot){
    for(unsigned attempt=0;attempt<4;attempt++){
        uint32_t state=__atomic_load_n(&p->state,__ATOMIC_ACQUIRE);
        unsigned index=state&3u;
        if(index>=3u||(state&12u))return 0;
        uint32_t desired=state|((index+1u)<<2);
        if(__atomic_compare_exchange_n(&p->state,&state,desired,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
            *slot=index;return 1;
        }
    }
    return 0;
}

static inline void vt_ui_unpin(VtcUiPublication *p){
    __atomic_fetch_and(&p->state,~UINT32_C(12),__ATOMIC_RELEASE);
}

static inline int vt_ui_read(VtcUiPublication *p,VtcUiSnapshot *s){
    unsigned slot;
    if(!vt_ui_pin(p,&slot))return 0;
    *s=p->slot[slot];
    vt_ui_unpin(p);
    return s->valid&&layout_valid(s->layout)&&prefs_valid(s->prefs);
}
#endif
