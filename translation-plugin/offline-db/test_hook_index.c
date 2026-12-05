#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "index.h"
#include "../offline-hook-probe/capture_core.h"

/* Replay exactly the bytes observed on the Vita in the successful v4
 * screenshot. The translated string is a local synthetic fixture. */
static const uint8_t observed[]={0x82,0xcb,0x82,0xa5,0x81,0x41,0x91,0xd2,0x82,0xc1,0x82,0xc4,0x81,0x60,0x81,0x49,0};
static unsigned read_bytes(void *ud,uint32_t addr,void *dst,unsigned max,unsigned unit){
    (void)ud;if(addr!=0x12340000u||unit!=1||max<sizeof(observed))return 0;
    memcpy(dst,observed,sizeof(observed));return sizeof(observed);
}
int main(void){
    char dir[]="/tmp/vto-replay-XXXXXX";assert(mkdtemp(dir));char p[256];snprintf(p,sizeof(p),"%s/test.sqlite",dir);
    VtoIndex db={0};const char *key="ねぇ、待って～！",*tr="欸，等等我～！";
    assert(vto_create(&db,p,"PCSG01157")==VTO_EXACT);
    assert(vto_add(&db,key,strlen(key),tr,strlen(tr))==VTO_EXACT);
    assert(vto_finish(&db)==VTO_EXACT);vto_close(&db);assert(vto_open(&db,p,"PCSG01157")==VTO_EXACT);
    VtcOfflineCapture c;uint32_t regs[16]={0};regs[4]=0x12340000u;
    assert(vtc_capture_init(&c,"PCSG01157","01.01"));assert(vtc_capture_hit(&c,regs,read_bytes,NULL)==1);
    char decoded[VTC_CAPTURE_TEXT_CAP],out[VTO_TEXT_MAX+1];size_t n=vtc_capture_poll(&c,decoded,sizeof(decoded)),m=0;
    /* CP932 0x8160 may decode to U+301C or U+FF5E depending on converter;
     * exact-key policy must match our actual decoder rather than guessing. */
    printf("replayed source: %s\n",decoded);
    assert(n==strlen(key)&&!memcmp(decoded,key,n));
    assert(vto_lookup(&db,decoded,n,out,sizeof(out),&m)==VTO_EXACT&&m==strlen(tr)&&!strcmp(out,tr));
    printf("disk lookup: %s\n",out);
    assert(vtc_capture_poll(&c,decoded,sizeof(decoded))==0);
    assert(vtc_capture_hit(&c,regs,read_bytes,NULL)==0);
    assert(vtc_capture_poll(&c,decoded,sizeof(decoded))==0);
    vto_close(&db);assert(!unlink(p)&&!rmdir(dir));
    puts("hook-index replay: real observed bytes, capture decoder, disk exact lookup, dedup PASS (host only)");return 0;
}
