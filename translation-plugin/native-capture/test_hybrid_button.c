#include "hybrid_button.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    VtcPrefs p=PREF_DEFAULT;
    for(unsigned x=0;x<=896;x++)for(unsigned y=0;y<=432;y+=16){
        VtcLayout l={x,y,0,0,0,0};unsigned hx=vth_button_x(l);
        assert(layout_valid(l)&&hx+64<=960&&(hx+64<=x||x+64<=hx));
        assert(vth_touch_owner(l,p,hx+32,y+32,1,1,0,0,1)==10);
        assert(vth_touch_owner(l,p,x+32,y+32,1,1,0,0,1)==2);
        assert(vth_touch_owner(l,p,x+32,y+88,1,1,0,0,1)==4);
        assert(vth_touch_owner(l,p,hx+32,y+32,1,1,0,1,1)==9);
        assert(vth_touch_owner(l,p,hx+32,y+32,1,1,1,0,1)==5);
        assert(vth_touch_owner(l,p,hx+32,y+32,1,1,0,0,0)!=10);
        assert(vth_touch_owner(l,p,hx+32,y+32,0,1,0,0,1)==1);
    }
    puts("hybrid button: 25116 anchor positions, independent touch targets, menu/selection precedence, hidden state PASS");return 0;
}
