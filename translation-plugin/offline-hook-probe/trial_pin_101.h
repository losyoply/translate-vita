/* Local test build only. Observed on the user's PCSG01157 patch 01.01 on
 * 2026-12-05: module path ux0:/patch/PCSG01157/eboot.bin, NID C19A3E88.
 * Independent objdump review: Thumb PUSH.W, SUB SP,#4, LDR r5,[SP,#40]
 * occupy the 8-byte patch window; no PC-relative or branch instruction.
 * On a second launch the MOVW r7 immediate at +10 changed from A968 to
 * 9F68. Preserve its opcode and destination; mask ONLY the Thumb MOVW
 * immediate fields (imm4:i:imm3:imm8). Every other bit remains pinned,
 * including all eight bytes in the actual patch window. The observed
 * variation is consistent with relocation, not proof of its cause.
 * This validates the patch window, not the semantics of r4 or stability. */
#ifndef VTC_TRIAL_PIN_101_H
#define VTC_TRIAL_PIN_101_H
#include "trial_status.h"
static const VtcTrialPin vtc_trial_pin_101={0xc19a3e88u,0x5c980u,
    {0x2d,0xe9,0xf0,0x4f,0x81,0xb0,0x0a,0x9d,0x0c,0x9b,0x4a,0xf6,0x68,0x17,0x0b,0x9e}};
static const uint8_t vtc_trial_mask_101[16]={
    0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,
    0xff,0xff,0xf0,0xfb,0x00,0x8f,0xff,0xff};
static inline unsigned vtc_trial_gate_101(const char *path,uint32_t nid,uint32_t off,const uint8_t sig[16],int thumb){
    if(!path||!sig||strcmp(path,"ux0:/patch/PCSG01157/eboot.bin")||thumb!=1||
       nid!=vtc_trial_pin_101.nid||off!=vtc_trial_pin_101.offset)return VTC_TRIAL_PIN_MISMATCH;
    for(unsigned i=0;i<16;i++)if((sig[i]^vtc_trial_pin_101.sig[i])&vtc_trial_mask_101[i])return VTC_TRIAL_PIN_MISMATCH;
    return VTC_TRIAL_READY;
}
#endif
