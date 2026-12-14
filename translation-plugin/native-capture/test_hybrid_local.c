#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "hybrid_local.h"
#include "hybrid_hook.h"
#include "hybrid_font.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static VtoGameLookup g;
static VthState s;
static uint8_t staging[PREF_PAGE_BYTES*VTC_PANEL_PAGES],panel[sizeof(staging)],ai[sizeof(staging)];
static int always_cancel(void *ctx){(void)ctx;return 1;}
int main(void){
    char dir[]="/tmp/vth-local-XXXXXX",path[256],source[256];assert(mkdtemp(dir));snprintf(path,sizeof(path),"%s/index.sqlite",dir);snprintf(source,sizeof(source),"%s/source.json",dir);
    VtoIndex idx={0};assert(vto_create(&idx,path,"PCSG01157")==VTO_EXACT);
    char key[]="こんにちは！";const char *text="繁體中文：你好！";
    /* Synthetic flat JSON, UTF-8 BOM, mixed literal/escaped characters,
     * independent newline entry, exact and normalized collision. No real
     * game data. Verify import all the way to the actual subtitle bitmap. */
    const char *json="\xef\xbb\xbf{\"こんにちは！\":\"繁體中文：\\u4f60好！\",\"改行\":\"第一行\\n第二行\",\"衝突\":\"甲\",\"衝突\":\"乙\",\"…あ…。\":\"……啊。\",\"……\":\"……\",\"？\":\"？\"}";
    FILE *f=fopen(source,"wb");assert(f&&fwrite(json,1,strlen(json),f)==strlen(json)&&!fclose(f));
    assert(vto_import_json(&idx,source)==VTO_EXACT&&idx.rows==7);assert(vto_finish(&idx)==VTO_EXACT);vto_close(&idx);
    char check[512]={0};f=fopen(source,"rb");assert(f&&fread(check,1,sizeof(check),f)==strlen(json)&&!fclose(f)&&!strcmp(check,json));assert(!unlink(source));
    /* Real SQLite fixture; emulate game_open's ready state after binding. */
    assert(vto_worker_bind(&g.worker,path,"PCSG01157",1)==VTO_EXACT);g.state=VTO_GAME_READY;
    vth_init(&s);assert(vth_configure(&s,VTH_AUTO,1,1,1));VthTicket a=vth_ai_manual(&s);assert(vth_dialogue(&s,1));VthTicket t=vth_hook_take(&s,0);VtcPrefs p=PREF_DEFAULT;VthBitmap b;VthRenderReport r;
    assert(vth_local_query(&g,t,key,strlen(key),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK&&r.glyphs==8&&!r.missing);assert(g.reply.length==strlen(text)&&!memcmp(g.reply.text,text,strlen(text)));assert(vth_publish(&s,t,b,staging,panel,sizeof(panel))&&s.shown.source==VTH_HOOK&&s.pending[VTH_AI].id==a.id);
    memset(ai,0xaa,sizeof(ai));assert(vth_publish(&s,a,b,ai,panel,sizeof(panel))&&panel[0]==0xaa);
    assert(vth_configure(&s,VTH_MANUAL,1,1,1));assert(!vth_hook_take(&s,0).id);t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,key,strlen(key),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK);assert(vth_publish(&s,t,b,staging,panel,sizeof(panel)));assert(s.shown.source==VTH_HOOK);
    assert(vth_dialogue(&s,2));t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,"missing",7,p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_MISSING&&!b.pages);assert(vth_finish_error(&s,t,VTH_MISSING)&&s.shown.source==VTH_HOOK&&!s.pending[VTH_AI].id);
    assert(vth_dialogue(&s,3));t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,key,strlen(key),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK);assert(vth_configure(&s,VTH_MANUAL,1,1,2));assert(!vth_publish(&s,t,b,staging,panel,sizeof(panel)));
    assert(vth_dialogue(&s,4));t=vth_hook_take(&s,1);const char *norm=" こんにちは!　";assert(vth_local_query(&g,t,norm,strlen(norm),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK&&r.glyphs==8&&!r.missing);assert(vth_publish(&s,t,b,staging,panel,sizeof(panel)));
    assert(vth_dialogue(&s,5));t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,"改行",strlen("改行"),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_OK&&!r.missing);assert(g.reply.length==strlen("第一行\n第二行")&&!memcmp(g.reply.text,"第一行\n第二行",g.reply.length));assert(vth_publish(&s,t,b,staging,panel,sizeof(panel)));
    assert(vth_dialogue(&s,6));t=vth_hook_take(&s,1);assert(vth_local_query(&g,t,"衝突",strlen("衝突"),p,vth_font_read,0,staging,sizeof(staging),&b,&r)==VTH_MISSING);
    /* Discovery candidates must not turn a fuzzy near-match or ambiguous
     * source into dialogue. The gate must not mutate the current reply. */
    VtoReply before=g.reply;VtoRequest req_before=g.request;
    g.worker.fuzzy=50;
    assert(vth_local_call_match(&g,key,strlen(key)));
    char normal_key[]=" こんにちは!　";
    assert(vth_local_call_match(&g,normal_key,strlen(normal_key)));
    char wrapped_key[]="こん#n にちは！";
    assert(vth_local_call_match(&g,wrapped_key,strlen(wrapped_key))==strlen(key)&&!strcmp(wrapped_key,key));
    char layout_key[]="こん\nにちは！";
    assert(vth_local_call_match(&g,layout_key,strlen(layout_key))==strlen(key)&&!strcmp(layout_key,key));
    assert(!vth_local_call_match(&g,"こんにちは",strlen("こんにちは")));
    assert(vth_local_call_match(&g,"衝突",strlen("衝突"))==VTH_CALL_REJECT);
    assert(!vth_local_call_match(&g,"選択肢",strlen("選択肢")));
    char short_key[]="…あ…。",punct_key[]="……",question_key[]="?",missing_short[]="…え…。";
    assert(vth_local_call_match(&g,short_key,strlen(short_key))==strlen(short_key));
    assert(vth_local_call_match(&g,punct_key,strlen(punct_key))==strlen(punct_key));
    assert(vth_local_call_match(&g,question_key,strlen(question_key)));
    assert(!vth_local_call_match(&g,missing_short,strlen(missing_short))); /* fuzzy is enabled, still no hit */
    assert(!vth_local_call_match(&g,"\xff",1));
    assert(!vth_local_call_match(&g,0,0));
    assert(g.worker.fuzzy==50&&!memcmp(&before,&g.reply,sizeof(before))&&!memcmp(&req_before,&g.request,sizeof(req_before)));
    /* A cancelled fuzzy lookup has no usable reply/bitmap; the new
     * dialogue can query and publish normally on the same worker. */
    assert(vth_dialogue(&s,7));t=vth_hook_take(&s,1);
    assert(vth_local_query_cancel(&g,t,"こんにちは",strlen("こんにちは"),p,vth_font_read,0,staging,sizeof(staging),&b,&r,always_cancel,0)==VTH_CANCELLED&&!b.pages&&!g.reply.length);
    assert(vth_dialogue(&s,8));assert(!vth_publish(&s,t,b,staging,panel,sizeof(panel)));t=vth_hook_take(&s,1);
    assert(vth_local_query_cancel(&g,t,key,strlen(key),p,vth_font_read,0,staging,sizeof(staging),&b,&r,always_cancel,0)==VTH_OK);
    assert(vth_publish(&s,t,b,staging,panel,sizeof(panel)));
    puts("CALL candidate gate: exact/normalized only, miss/ambiguity/invalid rejected, pending reply preserved PASS");
    vto_worker_close(&g.worker);assert(!unlink(path)&&!rmdir(dir));puts("JSON -> independent SQLite -> native CJK bitmap -> shared panel: BOM/escapes, original removed, exact/normalized, multiline, ambiguity, manual/AI, stale result PASS");return 0;
}
