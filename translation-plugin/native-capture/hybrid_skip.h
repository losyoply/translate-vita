/* GPL-3.0. Coalesce rapid dialogue changes; no queue and no allocation.
 * Only the local worker touches this state. Manual lookup bypasses quiet time. */
#ifndef VTC_HYBRID_SKIP_H
#define VTC_HYBRID_SKIP_H
#include <stdint.h>
#define VTH_QUIET_US UINT64_C(90000)
typedef struct {uint64_t changed;unsigned seen;} VthSkipGate;
static inline void vth_skip_changed(VthSkipGate *g,uint64_t now){g->changed=now;g->seen=1;}
static inline int vth_skip_ready(VthSkipGate *g,uint64_t now,int manual){
    if(!g->seen)return 0;
    if(now<g->changed)g->changed=now; /* clock discontinuity after resume */
    return manual||now-g->changed>=VTH_QUIET_US;
}
/* Time until the existing quiet window opens, not an additional delay. */
static inline uint32_t vth_skip_remaining(const VthSkipGate *g,uint64_t now){
    if(!g->seen||now<g->changed)return (uint32_t)VTH_QUIET_US;
    uint64_t elapsed=now-g->changed;
    return elapsed>=VTH_QUIET_US?0u:(uint32_t)(VTH_QUIET_US-elapsed);
}
#endif
