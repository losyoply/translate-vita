#include "haruka_color.h"
#include <assert.h>
#include <stdio.h>
static void check(const uint8_t *src,unsigned n,const uint8_t *expected,unsigned len){
    uint8_t p[128];assert(n<=sizeof(p));memcpy(p,src,n);
    assert(vthc_has_open(p,n));assert(vthc_parse(p,n)==len);
    if(len)assert(!memcmp(p,expected,len));
}
int main(void){
    assert(vthc_identity("PCSG01157",0x101,0xC19A3E88,0x5C980));
    assert(!vthc_identity("PCSG01157",0x100,0xC19A3E88,0x5C980));
    assert(!vthc_identity("PCSG01157",0x101,0,0x5C980));
    assert(!vthc_identity("PCSG01157",0x101,0xC19A3E88,0x5C981));
    assert(!vthc_identity("PCSG00753",0x101,0xC19A3E88,0x5C980));
    const uint8_t plain[]={0x82,0xA0,'k',0};assert(!vthc_has_open(plain,sizeof(plain)-1));
    const uint8_t trail[]={0x81,0x6b,1};assert(!vthc_has_open(trail,sizeof(trail)));
    const uint8_t colored[]={0x82,0xA0,0x6b,1,0x82,0xA2,0x6b,0,0x82,0xA4,'\n',0,0xFF};
    const uint8_t expected[]={0x82,0xA0,0x82,0xA2,0x82,0xA4,'\n'};
    check(colored,sizeof(colored),expected,sizeof(expected));
    check(colored,8,0,0);check(colored,11,0,0);
    const uint8_t multi[]={'a',0x6b,1,'b',0x6b,0,'c',0x6b,1,'d',0x6b,0,0};
    check(multi,sizeof(multi),(const uint8_t*)"abcd",4);
    const uint8_t nested[]={0x6b,1,'a',0x6b,1,'b',0x6b,0,0};check(nested,sizeof(nested),0,0);
    const uint8_t empty[]={0x6b,1,0x6b,0,0};check(empty,sizeof(empty),0,0);
    const uint8_t malformed[]={0x6b,1,'a',0x6b,0,0x82,0};check(malformed,sizeof(malformed),0,0);
    const uint8_t ctrl[]={0x6b,1,'a',0x6b,0,2,0};check(ctrl,sizeof(ctrl),0,0);
    puts("Haruka CP932 color: identity, ordinary text, trail byte, single/multiple tags, malformed/truncated PASS");
}
