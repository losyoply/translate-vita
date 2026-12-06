#include <assert.h>
#include <stdio.h>
#include "integrated_nav.h"
#include "config_edit.h"
int main(void){
    for(int i=0;i<5;i++){
        int y=128+i*60;
        assert(vt_nav_row(24,y)==VT_NAV_GAME);
        assert(vt_nav_row(821,y+55)==VT_NAV_GAME);
        assert(vt_nav_row(822,y+55)==VT_NAV_TOGGLE);
        assert(vt_nav_row(936,y)==VT_NAV_NONE);
        assert(vt_nav_row(24,y+56)==VT_NAV_NONE);
    }
    assert(vt_nav_row(24,127)==VT_NAV_NONE&&vt_nav_row(24,428)==VT_NAV_NONE);
    VtcGame games[2]={ {"PCSG01157",0},{"PCSG00001",0} };
    const char config[]="*PCSG01157\nux0:data/vitatranslate_offline_trial.suprx\n*PCSG00001\nux0:data/psv_translate_capture_v08.suprx\n";
    assert(config_scan(config,sizeof(config)-1,games,2)==0&&games[0].enabled&&games[1].enabled);
    puts("integrated game row navigation and read-only trial recognition PASS");return 0;
}
