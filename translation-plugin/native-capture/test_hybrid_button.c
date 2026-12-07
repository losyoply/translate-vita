#include "hybrid_button.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    VtcPrefs p=PREF_DEFAULT;
    for(unsigned x=0;x<=896;x++)for(unsigned y=0;y<=432;y+=16){
        VtcLayout l={x,y,0,0,0,0};unsigned hx=x>=72?x-72:x+72;
        assert(layout_valid(l));
        assert(prefs_owner(l,p,x+32,y+32,1,1,0,0)==2);
        assert(prefs_owner(l,p,x+32,y+88,1,1,0,0)==4);
        assert(prefs_owner(l,p,hx+32,y+32,1,0,0,0)==1);
        assert(prefs_owner(l,p,hx+32,y+32,1,1,0,1)==9);
        assert(prefs_owner(l,p,hx+32,y+32,1,1,1,0)==5);
    }
    assert(vth_menu_action(1,730,55)==VTH_MENU_CLOSE);
    assert(vth_menu_action(1,480,160)==VTH_MENU_AUTO);
    assert(vth_menu_action(1,660,160)==VTH_MENU_QUERY);
    assert(vth_menu_action(1,398,146)==VTH_MENU_AUTO);
    assert(vth_menu_action(1,749,189)==VTH_MENU_QUERY);
    assert(vth_menu_action(1,500,290)==VTH_MENU_NONE);
    assert(vth_menu_action(1,568,160)==VTH_MENU_NONE);
    assert(vth_menu_action(1,577,160)==VTH_MENU_NONE);
    assert(vth_menu_action(0,600,160)==VTH_MENU_NONE);
    assert(vth_fuzzy_action(1,398,198)==VTH_MENU_FUZZY_MINUS);
    assert(vth_fuzzy_action(1,749,241)==VTH_MENU_FUZZY_PLUS);
    assert(vth_fuzzy_action(1,580,220)==VTH_MENU_NONE);
    assert(vth_fuzzy_action(1,700,252)==VTH_MENU_NONE);
    assert(vth_fuzzy_action(0,700,220)==VTH_MENU_NONE);
    puts("single floating translation button, gear, released old hit area, local settings targets PASS");return 0;
}
