#include <assert.h>
#include <stdio.h>
#include "trial_pin_101.h"
#include "hook_place.h"
int main(void){
    const char *path="ux0:/patch/PCSG01157/eboot.bin";
    const VtcTrialPin *p=&vtc_trial_pin_101;
    assert(vjo_place_isa(p->sig,16,p->offset)==1);
    assert(vjo_place_check(p->sig,16,0x81000000,0,1)==VJO_PLACE_OK);
    assert(vtc_trial_gate_101(path,p->nid,p->offset,p->sig,1)==VTC_TRIAL_READY);
    assert(vtc_trial_gate_101("ux0:/app/PCSG01157/eboot.bin",p->nid,p->offset,p->sig,1)==VTC_TRIAL_PIN_MISMATCH);
    assert(vtc_trial_gate_101(path,p->nid,p->offset,p->sig,0)==VTC_TRIAL_PIN_MISMATCH);
    assert(vtc_trial_gate_101(path,p->nid+1,p->offset,p->sig,1)==VTC_TRIAL_PIN_MISMATCH);
    assert(vtc_trial_gate_101(path,p->nid,p->offset-0x90,p->sig,1)==VTC_TRIAL_PIN_MISMATCH);
    for(unsigned i=0;i<16;i++){
        uint8_t sig[16];memcpy(sig,p->sig,16);sig[i]^=1;
        assert(vtc_trial_gate_101(path,p->nid,p->offset,sig,1)==VTC_TRIAL_PIN_MISMATCH);
    }
    puts("local pin: placement, exact module path, NID, offset, ISA and all 16 bytes PASS");
}
