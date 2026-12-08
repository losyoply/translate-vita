#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "stride_record.h"
#include "stride_glyph_map.h"
#include "hybrid_local.h"
#include "hybrid_font.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#define MAP_N (sizeof(vt_stride_map)/sizeof(vt_stride_map[0]))
static VtoGameLookup g;
static uint8_t bitmap[PREF_PAGE_BYTES*VTC_PANEL_PAGES];
/* Synthetic text, not game script. Includes formatting and two lines. */
int main(void){
    assert(vtsr_identity("PCSG00491",0x0101,0x207BF219));
    assert(!vtsr_identity("PCSG00491",0x0100,0x207BF219));
    assert(!vtsr_identity("PCSG00491",0x0101,0x207BF218));
    assert(!vtsr_identity("PCSG00492",0x0101,0x207BF219));
    uint16_t words[VTSR_WORDS],taken[VTSR_WORDS];memset(words,0xff,sizeof(words));
    const uint16_t msg[]={0xff4d,0x005d,0x00da,0x00e7,0xff4c,0xfffe,0x00ea,0x00e0,0xfffe,0xfffb};
    memcpy(words+VTSR_START,msg,sizeof(msg));
    VtsrLatest latest={0};unsigned seen=0,used=0;char out[391];
    vtsr_offer(&latest,words,sizeof(words));
    assert(vtsr_take(&latest,&seen,taken)==1);
    assert(vtsr_parse(taken,VTSR_WORDS,vt_stride_map,MAP_N,out,sizeof(out),&used)==VTSR_OK);
    assert(!strcmp(out,"かじ\nせけ"));
    assert(!vtsr_take(&latest,&seen,taken));
    /* Real existing lookup/renderer with a synthetic index. */
    char dir[]="/tmp/vt-stride-XXXXXX",path[256],src[256];assert(mkdtemp(dir));
    snprintf(path,sizeof(path),"%s/index.sqlite",dir);snprintf(src,sizeof(src),"%s/input.json",dir);
    FILE *f=fopen(src,"wb");assert(f);assert(fputs("{\"かじせけ\":\"測試成功\"}",f)>=0&&!fclose(f));
    VtoIndex idx={0};assert(vto_create(&idx,path,"PCSG00491")==VTO_EXACT);
    assert(vto_import_json(&idx,src)==VTO_EXACT);assert(vto_finish(&idx)==VTO_EXACT);vto_close(&idx);
    assert(vto_worker_bind(&g.worker,path,"PCSG00491",1)==VTO_EXACT);g.state=VTO_GAME_READY;
    VthState s;vth_init(&s);assert(vth_configure(&s,VTH_AUTO,1,1,1));assert(vth_dialogue(&s,1));
    VthTicket t=vth_hook_take(&s,0);VthBitmap b;VthRenderReport r;VtcPrefs p=PREF_DEFAULT;
    assert(vth_local_query(&g,t,out,strlen(out),p,vth_font_read,0,bitmap,sizeof(bitmap),&b,&r)==VTH_OK);
    assert(!r.missing&&g.reply.length==strlen("測試成功")&&!memcmp(g.reply.text,"測試成功",g.reply.length));
    assert(vth_dialogue(&s,2));t=vth_hook_take(&s,0);
    assert(vth_local_query(&g,t,"未收錄",strlen("未收錄"),p,vth_font_read,0,bitmap,sizeof(bitmap),&b,&r)==VTH_MISSING);
    vto_worker_close(&g.worker);assert(!unlink(src)&&!unlink(path)&&!rmdir(dir));
    words[VTSR_START]=0xffaa;
    vtsr_offer(&latest,words,sizeof(words));assert(vtsr_take(&latest,&seen,taken)==1);
    assert(vtsr_parse(taken,VTSR_WORDS,vt_stride_map,MAP_N,out,sizeof(out),&used)==VTSR_UNKNOWN&&!out[0]);
    vtsr_offer(&latest,words,sizeof(words)-1);assert(vtsr_take(&latest,&seen,taken)==-1);
    for(unsigned i=0;i<1000;i++){words[0]=(uint16_t)i;vtsr_offer(&latest,words,sizeof(words));}
    assert(vtsr_take(&latest,&seen,taken)==1&&taken[0]==999);
    assert(!vtsr_take(&latest,&seen,taken));
    puts("Stride identity, UTF8, real SQLite/layout lookup, miss, CJK render, rejection, latest-only PASS");
    return 0;
}
