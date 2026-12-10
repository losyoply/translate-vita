#include "voice_frame.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const uint8_t v[]={7,8,'v','_','a','b','0','0','0','0','1',0,0x82,0xa0,0x82,0xa2,0x82,0xa4,0x82,0xa6,7,9,7,6,0};
    unsigned off=0,len=0;
    assert(vtv_identity("PCSG00753",0x0100,0x5A3A4551));
    assert(!vtv_identity("PCSG00491",0x0100,0x5A3A4551));
    assert(!vtv_identity("PCSG00753",0x0101,0x5A3A4551));
    assert(!vtv_identity("PCSG00753",0x0100,0));
    assert(vtv_frame(v,sizeof(v),&off,&len)&&off==12&&len==8);
    uint8_t w[sizeof(v)+45];memset(w,'x',45);memcpy(w+45,v,sizeof(v));
    assert(vtv_frame(w,sizeof(w),&off,&len)&&off==57&&len==8);
    w[30]=0;assert(!vtv_frame(w,sizeof(w),&off,&len));w[30]='x';
    assert(!vtv_frame(w,sizeof(w)-1,&off,&len));
    w[51]='x';assert(!vtv_frame(w,sizeof(w),&off,&len));w[51]='0';
    w[60]=7;assert(!vtv_frame(w,sizeof(w),&off,&len));
    assert(!vtv_frame(v,0,&off,&len));assert(!vtv_frame(v,513,&off,&len));
    for(size_t i=0;i<sizeof(v);i++)assert(!vtv_frame(v,i,&off,&len));
    puts("Voice frame: identity, observed layouts, truncation, controls, bounds PASS");
}
