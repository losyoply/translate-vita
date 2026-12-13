#include "pcsg00510_source.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(vt510_identity("PCSG00510",0x100,0xA5D54872u,0xB063Cu));
    assert(!vt510_identity("PCSG00708",0x100,0xA5D54872u,0xB063Cu));
    assert(!vt510_identity("PCSG00510",0x101,0xA5D54872u,0xB063Cu));
    assert(!vt510_identity("PCSG00510",0x100,0,0xB063Cu));
    VtwRange r[]={{0x1000,0x1000},{0x4000,0x100},{0xffffff00,0x200},{0,0}};
    assert(vtw_bound(r,4,0x1800,512)==512);
    assert(vtw_bound(r,4,0x1ff0,512)==16);
    assert(vtw_bound(r,4,0x2000,512)==0);
    assert(vtw_bound(r,4,0x3000,512)==0);
    assert(vtw_bound(r,4,0xffffff00,512)==0);
    assert(vtw_bound(r,4,0,512)==0);
    assert(vtw_bound(r,4,0x1000,0)==0);
    /* Exact R3 bytes include the MOVW i-bit and imm3, previously
     * transcribed incorrectly. R4 relocates both data and code. */
    uint8_t code[]={0x18,0x1c,0x51,0x46,0x60,0xf0,0x12,0xea,0x4b,0xf6,0x78,0x40,0xc8,0xf2,0x2a,0x50,0xd0,0xf8,0,0x80};
    VtwRange data[]={ {0x852a0000u,0x10000u} };
    assert(vtw_movimm(0xf64bu,0x4078u)==0xbc78u);
    assert(vtw_bootstrap(code,sizeof(code),data,1,512)==0x852aac70u);
    code[9]=0xf2;code[10]=0x18;code[11]=0x30;code[14]=0x3a;data[0].base=0x853a0000u;
    assert(vtw_movimm(0xf24bu,0x3018u)==0xb318u);
    assert(vtw_bootstrap(code,sizeof(code),data,1,512)==0x853aa310u);
    assert(!vtw_bootstrap(code,19,data,1,512));
    assert(!vtw_bootstrap(code,sizeof(code),r,4,512));
    code[0]=0;assert(!vtw_bootstrap(code,sizeof(code),data,1,512));code[0]=0x18;
    code[11]|=1;assert(!vtw_bootstrap(code,sizeof(code),data,1,512));
    VtwStable s={0};uint8_t raw[]={1,2,3};
    assert(vtw_sample(&s,0x1000,raw,3)==1&&!vtw_take(&s,0x1000));
    assert(vtw_sample(&s,0x1000,raw,3)==2&&vtw_take(&s,0x1000)&&!vtw_take(&s,0x1000));
    raw[2]=4;assert(vtw_sample(&s,0x1000,raw,3)==1&&!vtw_take(&s,0x1000));
    assert(vtw_sample(&s,0x1000,raw,3)==2&&!vtw_take(&s,0x1004));
    assert(vtw_take(&s,0x1000));assert(!vtw_sample(&s,0,0,0)&&!vtw_take(&s,0x1000));
    assert(vtw_sample(&s,0x1004,raw,3)==1&&!vtw_take(&s,0x1004));
    assert(!vtw_sample(&s,0x1004,raw,VTW_RAW));
    puts("CALL source watch: resident range boundaries, overflow, unknown pointers PASS");
    return 0;
}
