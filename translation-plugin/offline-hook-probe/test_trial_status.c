#include <assert.h>
#include <stdio.h>
#include "trial_status.h"
#include "trial_version.h"
int main(void) {
    VtcTrialView v;
    assert(vtc_trial_candidate("",VTC_VER_UNKNOWN));
    assert(vtc_trial_candidate("01.01",VTC_VER_RUNTIME));
    assert(vtc_trial_candidate("01.01",VTC_VER_INSTALLED));
    assert(!vtc_trial_candidate("01.00",VTC_VER_RUNTIME));
    assert(!vtc_trial_candidate("01.00",VTC_VER_INSTALLED));
    assert(!vtc_trial_candidate(NULL,VTC_VER_RUNTIME));
    VtcTrialPin pin={0x12345678,0x5c980,{0x11,0x22,0x33}};
    uint8_t sig[16];memcpy(sig,pin.sig,16);
    assert(vtc_trial_pin_gate(NULL,pin.nid,pin.offset,sig)==VTC_TRIAL_PIN_REQUIRED);
    assert(vtc_trial_pin_gate(&pin,pin.nid,pin.offset,sig)==VTC_TRIAL_READY);
    assert(vtc_trial_pin_gate(&pin,0x12345679,pin.offset,sig)==VTC_TRIAL_PIN_MISMATCH);
    assert(vtc_trial_pin_gate(&pin,pin.nid,0x5c8f0,sig)==VTC_TRIAL_PIN_MISMATCH);
    sig[15]=1;assert(vtc_trial_pin_gate(&pin,pin.nid,pin.offset,sig)==VTC_TRIAL_PIN_MISMATCH);
    uint8_t disk[VTC_TRIAL_PIN_BYTES]={ 'V','T','C','P','I','N','0','1',0x78,0x56,0x34,0x12,0x80,0xc9,0x05,0,0x11,0x22,0x33 };
    VtcTrialPin parsed;
    assert(vtc_trial_pin_parse(&parsed,disk,sizeof(disk)));
    assert(vtc_trial_pin_gate(&parsed,pin.nid,pin.offset,pin.sig)==VTC_TRIAL_READY);
    assert(!vtc_trial_pin_parse(&parsed,disk,sizeof(disk)-1)&&!parsed.nid);
    disk[12]=0xf0;assert(!vtc_trial_pin_parse(&parsed,disk,sizeof(disk)));disk[12]=0x80;
    disk[0]='X';assert(!vtc_trial_pin_parse(&parsed,disk,sizeof(disk)));disk[0]='V';
    memset(disk+16,0,16);assert(!vtc_trial_pin_parse(&parsed,disk,sizeof(disk)));
    uint8_t raw[512];memset(raw,0x82,sizeof(raw));raw[1]=0xa0;
    vtc_trial_view(&v,VTC_TRIAL_HOOKED,pin.nid,pin.offset,sig,0,12,3,raw,sizeof(raw));
    assert(!strcmp(v.line[1],"HOOK ACTIVE - ADVANCE DIALOGUE"));
    assert(strstr(v.line[2],"OFFSET 0005C980"));
    assert(strstr(v.line[3],"112233"));
    assert(strstr(v.line[4],"BYTES 0200"));
    assert(!strncmp(v.line[5],"82A0",4));
    assert(strlen(v.line[8])==48);
    assert(strstr(v.line[9],"PREFIX ONLY"));
    vtc_trial_version(&v,"01.01");assert(strstr(v.line[1],"VER 01.01"));
    vtc_trial_view(&v,VTC_TRIAL_PIN_REQUIRED,0,0,NULL,-1,0,0,NULL,0);
    assert(strstr(v.line[1],"SIGNATURE NOT PINNED"));
    assert(!v.line[5][0]);
    assert(strstr(v.line[2],"FFFFFFFF"));
    vtc_trial_version(&v,NULL);assert(strstr(v.line[1],"VER ?"));
    for(unsigned i=0;i<VTC_TRIAL_ROWS;i++)assert(strlen(v.line[i])<VTC_TRIAL_COLS);
    puts("trial-status: signature gates, readable status, bounded raw preview PASS");
}
