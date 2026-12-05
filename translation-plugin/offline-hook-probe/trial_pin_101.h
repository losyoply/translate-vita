/* Local test build only. Observed on the user's PCSG01157 patch 01.01 on
 * 2026-12-05: module path ux0:/patch/PCSG01157/eboot.bin, NID C19A3E88.
 * Independent objdump review: Thumb PUSH.W, SUB SP,#4, LDR r5,[SP,#40]
 * occupy the 8-byte patch window; no PC-relative or branch instruction.
 * This validates the patch window, not the semantics of r4 or stability. */
#ifndef VTC_TRIAL_PIN_101_H
#define VTC_TRIAL_PIN_101_H
#include "trial_status.h"
static const VtcTrialPin vtc_trial_pin_101={0xc19a3e88u,0x5c980u,
    {0x2d,0xe9,0xf0,0x4f,0x81,0xb0,0x0a,0x9d,0x0c,0x9b,0x4a,0xf6,0x68,0x17,0x0b,0x9e}};
static inline unsigned vtc_trial_gate_101(const char *path,uint32_t nid,uint32_t off,const uint8_t sig[16],int thumb){
    if(!path||strcmp(path,"ux0:/patch/PCSG01157/eboot.bin")||thumb!=1)return VTC_TRIAL_PIN_MISMATCH;
    return vtc_trial_pin_gate(&vtc_trial_pin_101,nid,off,sig);
}
#endif
