#ifndef VT_INTEGRATED_NAV_H
#define VT_INTEGRATED_NAV_H
enum {VT_NAV_NONE,VT_NAV_GAME,VT_NAV_TOGGLE};
static inline unsigned vt_nav_row(int x,int y){
    if(y<128||y>=428||((y-128)%60)>=56||x<24||x>=936)return VT_NAV_NONE;
    return x>=822?VT_NAV_TOGGLE:VT_NAV_GAME;
}
#endif
