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
    const uint8_t second[16]={0x2d,0xe9,0xf0,0x4f,0x81,0xb0,0x0a,0x9d,0x0c,0x9b,0x49,0xf6,0x68,0x77,0x0b,0x9e};
    assert(vtc_trial_gate_101(path,p->nid,p->offset,second,1)==VTC_TRIAL_READY);
    assert(vjo_place_check(second,16,0x81000000,0,1)==VJO_PLACE_OK);
    assert(vtc_trial_gate_101(path,p->nid,p->offset,NULL,1)==VTC_TRIAL_PIN_MISMATCH);
    unsigned masked=0,fixed=0;
    for(unsigned i=0;i<16;i++)for(unsigned bit=0;bit<8;bit++){
        uint8_t sig[16];memcpy(sig,p->sig,16);sig[i]^=(1u<<bit);
        unsigned expected=(vtc_trial_mask_101[i]&(1u<<bit))?VTC_TRIAL_PIN_MISMATCH:VTC_TRIAL_READY;
        assert(vtc_trial_gate_101(path,p->nid,p->offset,sig,1)==expected);
        if(expected==VTC_TRIAL_READY)masked++;else fixed++;
    }
    assert(masked==16&&fixed==112);
    for(unsigned imm=0;imm<=0xffff;imm++){
        uint8_t sig[16];memcpy(sig,p->sig,16);
        unsigned a=0xf240u|((imm>>12)&15u)|((imm>>1)&0x400u);
        unsigned b=0x0700u|((imm<<4)&0x7000u)|(imm&255u);
        sig[10]=a;sig[11]=a>>8;sig[12]=b;sig[13]=b>>8;
        assert(vtc_trial_gate_101(path,p->nid,p->offset,sig,1)==VTC_TRIAL_READY);
    }
    puts("local pin: both observed signatures, 112 fixed-bit mutations refused, all 65536 MOVW immediates accepted PASS");
}
