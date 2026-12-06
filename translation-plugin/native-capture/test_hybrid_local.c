#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "hybrid_local.h"
#include "hybrid_font.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static VtoGameLookup g;
static VthState s;
static uint8_t staging[PREF_PAGE_BYTES*VTC_PANEL_PAGES],panel[sizeof(staging)],ai[sizeof(staging)];
int main(void){
    char dir[]="/tmp/vth-local-XXXXXX",path[256];assert(mkdtemp(dir));snprintf(path,sizeof(path),"%s/index.sqlite",dir);
    VtoIndex idx={0};assert(vto_create(&idx,path,"PCSG01157")==VTO_EXACT);
    const char *key="こんにちは！",*text="繁體中文：你好！";assert(vto_add(&idx,key,strlen(key),text,strlen(text))==VTO_EXACT);assert(vto_finish(&idx)==VTO_EXACT);vto_close(&idx);
    /* Real SQLite fixture; emulate game_open's ready state after binding. */
    assert(vto_worker_bind(&g.worker,path,"PCSG01157",1)==VTO_EXACT);g.state=VTO_GAME_READY;
    vth_init(&s);assert(vth_configure(&s,VTH_AUTO,1,1,1));VthTicket a=vth_ai_manual(&s);assert(vth_dialogue(&s,1));VthTicket t=vth_hook_take(&s,0);VtcPrefs p=PREF_DEFAULT;VthBitmap b;VthRenderReport r;
    assert(vth_local_query(&g,t,key,strlen(key),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK&&r.glyphs==8&&!r.missing);assert(g.reply.length==strlen(text)&&!memcmp(g.reply.text,text,strlen(text)));assert(vth_publish(&s,t,b,staging,panel,sizeof(panel))&&s.shown.source==VTH_HOOK&&s.pending[VTH_AI].id==a.id);
    memset(ai,0xaa,sizeof(ai));assert(vth_publish(&s,a,b,ai,panel,sizeof(panel))&&panel[0]==0xaa);
    assert(vth_configure(&s,VTH_MANUAL,1,1,1));assert(!vth_hook_take(&s,0).id);t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,key,strlen(key),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK);assert(vth_publish(&s,t,b,staging,panel,sizeof(panel)));assert(s.shown.source==VTH_HOOK);
    assert(vth_dialogue(&s,2));t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,"missing",7,p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_MISSING&&!b.pages);assert(vth_finish_error(&s,t,VTH_MISSING)&&s.shown.source==VTH_HOOK&&!s.pending[VTH_AI].id);
    assert(vth_dialogue(&s,3));t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,key,strlen(key),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK);assert(vth_configure(&s,VTH_MANUAL,1,1,2));assert(!vth_publish(&s,t,b,staging,panel,sizeof(panel)));
    vto_worker_close(&g.worker);assert(!unlink(path)&&!rmdir(dir));puts("real SQLite -> native CJK bitmap -> shared panel: exact, manual repeat, AI completion, miss, stale pack result PASS");return 0;
}
