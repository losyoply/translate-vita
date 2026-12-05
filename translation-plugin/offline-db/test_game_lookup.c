#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "game_lookup.h"
#include "../offline-manager/import_job.h"
#include "../offline-manager/catalog.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static VtoGameLookup g;
static void put(const char *p,const char *s){FILE *f=fopen(p,"wb");assert(f);assert(fwrite(s,1,strlen(s),f)==strlen(s));assert(!fclose(f));}
int main(int argc,char **argv){
    if(argc==2){assert(vto_game_open(&g,argv[1],"PCSG01157",1));const char *key="ねぇ、待って～！";assert(vto_game_line(&g,key,strlen(key)));assert(g.session.shown.status==VTO_REPLY_EXACT);printf("real-pack replay: %.*s / %.*s\n",(int)strlen(key),key,(int)g.session.shown.length,g.session.shown.text);vto_game_close(&g);return 0;}
    char root[]="/tmp/vto-game-XXXXXX",p[768];assert(mkdtemp(root));assert(vou_make_dirs(root));
    assert(!vto_game_open(&g,root,"PCSG01157",1)&&g.state==VTO_GAME_NO_SELECTION);
    snprintf(p,sizeof(p),"%s/import/a.json",root);put(p,"{\"a\":\"甲\",\"b\":\"乙\"}");
    VouImportJob j={0};assert(vou_job_prepare(&j,root,"PCSG01157","a.json",1));vou_job_run(&j);assert(vou_job_state(&j)==VOU_JOB_OK);
    VouCatalog c;assert(vou_catalog_scan(&c,root,"PCSG01157")&&c.count==1);assert(vou_catalog_select(&c,root,"PCSG01157",0));
    assert(vto_game_open(&g,root,"PCSG01157",1)&&g.generation==1);assert(vto_game_line(&g,"a",1));assert(g.session.shown.status==VTO_REPLY_EXACT&&g.session.shown.length==strlen("甲")&&!memcmp(g.session.shown.text,"甲",strlen("甲")));assert(!vto_game_line(&g,"a",1)&&g.queries==1);assert(vto_game_line(&g,"missing",7)&&g.session.shown.status==VTO_REPLY_MISSING&&g.session.shown.length==0);vto_game_close(&g);
    assert(!vto_game_open(&g,root,"PCSG00001",2)&&g.state==VTO_GAME_NO_SELECTION);
    snprintf(p,sizeof(p),"%s/index/PCSG01157/selection.a",root);assert(!unlink(p));
    snprintf(p,sizeof(p),"%s/index/PCSG01157/p0000000000000001/index.sqlite",root);assert(!unlink(p));
    snprintf(p,sizeof(p),"%s/index/PCSG01157/p0000000000000001",root);assert(!rmdir(p));
    snprintf(p,sizeof(p),"%s/index/PCSG01157",root);assert(!rmdir(p));snprintf(p,sizeof(p),"%s/index",root);assert(!rmdir(p));snprintf(p,sizeof(p),"%s/import/a.json",root);assert(!unlink(p));snprintf(p,sizeof(p),"%s/import",root);assert(!rmdir(p)&&!rmdir(root));
    puts("game lookup: selection, exact/miss, duplicate suppression, cross-title refusal PASS");return 0;
}
