#include "mono_dialogue_00708.h"
#include <assert.h>
#include <stdio.h>
static void sprite(VmdCapture *s,const uint16_t *u,unsigned n){uint8_t b[VMD_UNITS*2];assert(n<=VMD_UNITS);for(unsigned i=0;i<n;i++){b[2*i]=(uint8_t)u[i];b[2*i+1]=(uint8_t)(u[i]>>8);}vmd_sprite(s,b,n);}
int main(void){
    VmdCapture s={.begin=0x1000,.end=0x1200};char out[VMD_CAP];
    const uint16_t name[]={0x6bcd},a[]={0x660e,0x65e5,'$',0x306b,'\r','\n',0x884c,0x304f,0x3002},b[]={0x8cb7,0x3044,0x7269,0x3002};
    vmd_render(&s,1);assert(vmd_caller(&s,0x1010,1)&&!vmd_caller(&s,0x1200,1)&&!vmd_caller(&s,0x1010,2));
    sprite(&s,name,1);sprite(&s,a,sizeof(a)/2);vmd_render(&s,1);assert(vmd_poll(&s,out,sizeof(out))&&!strcmp(out,"明日に\n行く。"));
    for(unsigned i=0;i<1000;i++){sprite(&s,name,1);sprite(&s,a,sizeof(a)/2);vmd_render(&s,1);}assert(!vmd_poll(&s,out,sizeof(out))&&s.duplicate==1000&&s.accepted==1);
    vmd_sprite(&s,0,0);sprite(&s,b,sizeof(b)/2);vmd_render(&s,1);assert(vmd_poll(&s,out,sizeof(out))&&!strcmp(out,"買い物。"));
    sprite(&s,a,sizeof(a)/2);vmd_render(&s,1);assert(vmd_poll(&s,out,sizeof(out))&&!strcmp(out,"明日に\n行く。")); /* one centered message */
    sprite(&s,name,1);sprite(&s,b,sizeof(b)/2);sprite(&s,a,sizeof(a)/2);vmd_render(&s,1);assert(!vmd_poll(&s,out,sizeof(out)));
    sprite(&s,name,1);vmd_sprite(&s,0,0);vmd_render(&s,1);assert(!vmd_poll(&s,out,sizeof(out)));
    uint16_t longline[VMD_UNITS];for(unsigned i=0;i<VMD_UNITS;i++)longline[i]=0x3042; sprite(&s,longline,VMD_UNITS);vmd_render(&s,1);assert(vmd_poll(&s,out,sizeof(out))==1536);
    uint16_t bad[]={0xd800,0x3042};sprite(&s,bad,2);vmd_render(&s,1);assert(!vmd_poll(&s,out,sizeof(out)));
    sprite(&s,b,sizeof(b)/2);vmd_render(&s,2);assert(!vmd_poll(&s,out,sizeof(out)));
    puts("Mono render-only selection, dedup, complete UTF-16, invalid data and 1536-byte key tests PASS");return 0;
}
