#include <assert.h>
#include <stdio.h>
#include "trial_paint.h"

/* Padded pitch catches writes into padding and beyond the visible panel. */
static uint32_t frame[1024u*544u+16u];
int main(int argc,char **argv){
    VtcTrialView v;
    uint8_t sig[16]={0x11,0x22,0x33,0x44};
    /* Synthetic CP932 bytes, not extracted from a game. */
    uint8_t raw[]={0x82,0xb1,0x82,0xf1,0x82,0xc9,0x82,0xbf,0x82,0xcd};
    vtc_trial_view(&v,VTC_TRIAL_HOOKED,0x12345678,0x5c980,sig,0,12,2,raw,sizeof(raw));
    vtc_trial_version(&v,"01.01");
    for(unsigned i=0;i<sizeof(frame)/sizeof(frame[0]);i++)frame[i]=0xff505050;
    vtc_trial_paint(frame,1024,&v);
    unsigned light=0;
    for(unsigned y=0;y<544;y++)for(unsigned x=0;x<1024;x++){
        uint32_t p=frame[y*1024+x];
        if(y<8||y>=300||x<8||x>=888)assert(p==0xff505050);
        else {assert(p==0xff201810||p==0xfff4f4f4);light+=p==0xfff4f4f4;}
    }
    assert(light>100);
    for(unsigned i=1024u*544u;i<sizeof(frame)/sizeof(frame[0]);i++)assert(frame[i]==0xff505050);
    if(argc==2){
        FILE *f=fopen(argv[1],"wb");assert(f);
        fprintf(f,"P6\n960 544\n255\n");
        for(unsigned y=0;y<544;y++)for(unsigned x=0;x<960;x++){
            uint32_t p=frame[y*1024+x];unsigned char rgb[3]={(uint8_t)p,(uint8_t)(p>>8),(uint8_t)(p>>16)};
            assert(fwrite(rgb,1,3,f)==3);
        }
        assert(!fclose(f));
    }
    puts("trial-paint: opaque glyphs, panel bounds, padded pitch and end canaries PASS");
    return 0;
}
