#ifndef VTC_HYBRID_BUTTON_H
#define VTC_HYBRID_BUTTON_H
#include "prefs.h"
enum {VTH_MENU_NONE,VTH_MENU_CLOSE,VTH_MENU_AUTO,VTH_MENU_QUERY};
static inline unsigned vth_menu_action(int page,int x,int y){
    if(page&&vtc_inside(x,y,690,36,86,44))return VTH_MENU_CLOSE;
    if(page==1&&vtc_inside(x,y,398,146,170,44))return VTH_MENU_AUTO;
    if(page==1&&vtc_inside(x,y,578,146,172,44))return VTH_MENU_QUERY;
    return VTH_MENU_NONE;
}
#endif
