#include <assert.h>
#include <stdio.h>
#include "offline_ui.h"
int main(void){
    VouState s;vou_init(&s);assert(s.game==VOU_NONE&&s.file==VOU_NONE&&s.font==26&&s.page==VOU_GAMES);
    assert(vou_back_page(VOU_HOME)==VOU_GAMES&&vou_back_page(VOU_GAMES)==VOU_GAMES&&vou_back_page(VOU_PACKS)==VOU_HOME&&vou_back_page(VOU_SOURCES)==VOU_HOME&&vou_back_page(VOU_SUBTITLE)==VOU_HOME);
    vou_page(&s,VOU_GAMES);vou_move(&s,10,0,8);assert(s.gcursor==8&&s.gfirst==5);vou_select(&s,10,0);assert(s.game==8);
    vou_move(&s,10,0,-20);assert(s.gcursor==0&&s.gfirst==0&&s.game==8);
    vou_page(&s,VOU_SOURCES);vou_select(&s,10,0);assert(s.file==VOU_NONE);vou_move(&s,10,6,100);assert(s.fcursor==5&&s.ffirst==2);vou_select(&s,10,6);assert(s.file==5);
    vou_rescan(&s);assert(s.file==VOU_NONE&&s.game==8&&s.fcursor==0&&s.ffirst==0);
    vou_page(&s,VOU_SUBTITLE);vou_select(&s,0,0);assert(s.trigger==VOU_MANUAL);vou_select(&s,0,0);assert(s.trigger==VOU_PAUSE);vou_select(&s,0,0);assert(s.trigger==VOU_AUTO);
    vou_font(&s,-100);assert(s.font==16);vou_font(&s,100);assert(s.font==36);
    assert(vou_file_kind("a.JSON")==VOU_JSON&&vou_file_kind("a.sqlite3")==VOU_SQLITE&&vou_file_kind("a.db")==VOU_SQLITE);
    assert(!vou_file_kind("../a.json")&&!vou_file_kind("ux0:a.json")&&!vou_file_kind("a.sqlite-wal")&&!vou_file_kind(".json"));
    for(int i=0;i<3;i++){assert(vou_menu_at(24,200+i*60)==i);assert(vou_menu_at(935,253+i*60)==i);assert(vou_menu_at(24,254+i*60)==-1);}
    for(int i=0;i<4;i++){assert(vou_row_at(24,152+i*58)==i);assert(vou_row_at(935,205+i*58)==i);assert(vou_row_at(24,206+i*58)==-1);}
    assert(vou_footer_at(24,440)==VOU_BACK&&vou_footer_at(208,440)==VOU_PREV&&vou_footer_at(328,440)==VOU_NEXT&&vou_footer_at(456,440)==VOU_RESCAN&&vou_footer_at(688,440)==VOU_SELECT);
    assert(vou_footer_at(936,440)==VOU_NOOP&&vou_footer_at(688,488)==VOU_NOOP&&vou_menu_at(23,200)==-1&&vou_row_at(936,152)==-1);
    puts("offline UI: hierarchical back, selection, paging, rescans, draft trigger/font, path and touch geometry PASS");return 0;
}
