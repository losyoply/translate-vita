#ifndef VT_HYBRID_STARTUP_H
#define VT_HYBRID_STARTUP_H
#include "hybrid_state.h"
#include "../offline-db/broker_protocol.h"
/* Only a successful bounded read-only probe authorizes a Hook worker.
 * OFF is an ordinary idle state; no probe or offline worker is needed. */
#define VTH_START_DISABLED 1
static inline int vth_startup_gate(int policy_rc,unsigned mode,int (*probe)(void)){
    if(policy_rc)return policy_rc;
    if(mode==VTH_OFF)return VTH_START_DISABLED;
    if(mode>VTH_PAUSED||!probe)return VTB_INVALID;
    return probe();
}
#endif
