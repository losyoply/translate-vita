#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "hook_profile.h"
#include "../native-capture/hook_site_core.h"
#include "custom_profile.h"
static unsigned char archive[128*1024];static unsigned bytes;static VjoHookProfile p;
static int rd(void *ud,void *dst,unsigned n,uint32_t off){(void)ud;if(off>bytes||n>bytes-off)return -1;memcpy(dst,archive+off,n);return (int)n;}
static void load(const char *title){int n=vjo_hook_profile_read(rd,0,bytes,title,p.raw,sizeof(p.raw));assert(n>0&&vjo_hook_profile_parse(&p,title,(unsigned)n));}
typedef struct {const unsigned char *p;unsigned n;} Memory;
static unsigned mem(void *ud,uint32_t addr,void *out,unsigned max,unsigned unit){Memory *m=ud;if(addr<0x1000||addr-0x1000>=m->n)return 0;unsigned off=addr-0x1000,n=m->n-off;if(n>max)n=max;if(!unit&&n!=max)return 0;unsigned char *d=out;if(unit==2){n&=~1u;for(unsigned i=0;i<n;i+=2){d[i]=m->p[off+i];d[i+1]=m->p[off+i+1];if(!(d[i]|d[i+1]))return i+2;}}else for(unsigned i=0;i<n;i++){d[i]=m->p[off+i];if(unit==1&&!d[i])return i+1;}return n;}
static const VjoLunaSite *site(uint16_t version){for(unsigned i=0;i<p.nl;i++)if(vjo_luna_ported(&p.luna[i])&&vjo_luna_version_ok(p.luna,p.nl,&p.luna[i],version))return &p.luna[i];return 0;}
int main(int argc,char **argv){assert(argc==3);FILE *f=fopen(argv[1],"rb");assert(f);bytes=(unsigned)fread(archive,1,sizeof(archive),f);assert(feof(f)&&!fclose(f));
    uint32_t regs[16]={0};uint8_t raw[512];unsigned enc;char out[1537];
    load("PCSG01157");const VjoLunaSite *s=site(0x0101);assert(s&&s->addr==0x80060980&&s->reg==4);assert(site(0x0100)->addr==0x800608f0);
    static const uint8_t line[]={0x82,0xa0,0x0a,0x82,0xa2,0};Memory m={line,sizeof(line)};regs[4]=0x1000;
    unsigned n=vt_site_capture(s,0,regs,mem,&m,raw,sizeof(raw),&enc);assert(n==5&&vjo_luna_text(s,raw,n,enc,out,sizeof(out))&&!strcmp(out,"あい"));m.n--;assert(!vt_site_capture(s,0,regs,mem,&m,raw,sizeof(raw),&enc));
    unsigned off=0x5c980;uint8_t sig[]={0x2d,0xe9,0xf0,0x4f,0x81,0xb0,0x0a,0x9d,0x0c,0x9b,0x4a,0xf6,0x68,0x17,0x0b,0x9e};uint8_t *code=calloc(1,off+16);assert(code);memcpy(code+off,sig,16);assert(vjo_luna_offset(s,0x81000000,off+16)==off&&vjo_place_check(code,off+16,0x81000000,off,1)==VJO_PLACE_OK);code[off]=0;assert(vjo_place_check(code,off+16,0x81000000,off,1)!=VJO_PLACE_OK);free(code);
    load("PCSG00992");s=site(0x0100);assert(s&&s->reg==1&&s->addr==0x800a927e);static const uint8_t joined[]={0x82,0xa0,0,0x82,0xa2,0,0};m.p=joined;m.n=sizeof(joined);regs[1]=0x1000;n=vt_site_capture(s,0,regs,mem,&m,raw,sizeof(raw),&enc);assert(n==4&&vjo_luna_text(s,raw,n,enc,out,sizeof(out))&&!strcmp(out,"あい"));
    VjoPlaceVerified v={0};v.reg=0;v.encoding=VJO_HOOK_ENC_UTF16LE;v.read=VJO_PLACE_READ_STRING;static const uint8_t u16[]={0x42,0x30,0x44,0x30,0,0};m.p=u16;m.n=sizeof(u16);regs[0]=0x1000;n=vt_site_capture(0,&v,regs,mem,&m,raw,sizeof(raw),&enc);assert(n==4&&vjo_hook_decode(enc,raw,n,out,sizeof(out),0)&&!strcmp(out,"あい"));m.n=4;assert(!vt_site_capture(0,&v,regs,mem,&m,raw,sizeof(raw),&enc));
    v.encoding=VJO_HOOK_ENC_UTF8;static const uint8_t utf8[]="日本語";m.p=utf8;m.n=sizeof(utf8);n=vt_site_capture(0,&v,regs,mem,&m,raw,sizeof(raw),&enc);assert(n==sizeof(utf8)-1&&vjo_hook_decode(enc,raw,n,out,sizeof(out),0)&&!strcmp(out,"日本語"));
    f=fopen(argv[2],"rb");assert(f);unsigned c=(unsigned)fread(p.raw,1,sizeof(p.raw),f);assert(feof(f)&&!fclose(f));assert(vt_custom_valid(p.raw,c,"PCSG00992")&&!vt_custom_valid(p.raw,c,"PCSG01157"));assert(vjo_hook_profile_parse(&p,"PCSG00992",c)&&p.nv==1);p.raw[c-1]^=1;assert(!vt_custom_valid(p.raw,c,"PCSG00992"));
    puts("profiles: PCSG01157 version selection/known placement, PCSG00992 joined CP932, UTF-8/UTF-16, clipped string rejection, custom title/checksum PASS");return 0;
}
