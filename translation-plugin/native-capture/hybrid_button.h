#ifndef VTC_HYBRID_BUTTON_H
#define VTC_HYBRID_BUTTON_H
#include "prefs.h"
/* Place next to the existing AI button, never overlap its gear or touch
 * target. Share the existing draggable anchor for this trial. */
static inline unsigned vth_button_x(VtcLayout l){return l.bx>=72?l.bx-72:l.bx+72;}
static inline unsigned vth_touch_owner(VtcLayout l,VtcPrefs p,int x,int y,int visible,int result,int selecting,int menu,int hook){
    if(visible&&hook&&!menu&&!selecting&&vtc_inside(x,y,vth_button_x(l),l.by,64,64))return 10;
    return prefs_owner(l,p,x,y,visible,result,selecting,menu);
}
#endif
