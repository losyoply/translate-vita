#ifndef VTC_LAYOUT_H
#define VTC_LAYOUT_H
#include "panel_protocol.h"
#define VTC_CLUSTER_H 112
#define VTC_REGION_OFFSET 70
#define VTC_REGION_SIZE 42
#define VTC_HOLD_US 350000u
typedef struct {unsigned bx,by,x,y,w,h;} VtcLayout;
static inline int vtc_clamp(int v,int hi){return v<0?0:v>hi?hi:v;}
static inline int layout_valid(VtcLayout v){
    return v.bx<=960-VTC_BUTTON_W && v.by<=544-VTC_CLUSTER_H &&
        ((!v.x&&!v.y&&!v.w&&!v.h)||(v.w>=16&&v.h>=16&&v.x<960&&v.y<544&&v.w<=960-v.x&&v.h<=544-v.y));
}
static inline VtcLayout layout_move(VtcLayout v,int x,int y){
    v.bx=(unsigned)vtc_clamp(x,960-VTC_BUTTON_W);
    v.by=(unsigned)vtc_clamp(y,544-VTC_CLUSTER_H);return v;
}
static inline VtcLayout layout_box(VtcLayout v,int x0,int y0,int x1,int y1){
    x0=vtc_clamp(x0,960);x1=vtc_clamp(x1,960);
    y0=vtc_clamp(y0,544);y1=vtc_clamp(y1,544);
    v.x=(unsigned)(x0<x1?x0:x1);v.y=(unsigned)(y0<y1?y0:y1);
    v.w=(unsigned)(x0<x1?x1-x0:x0-x1);v.h=(unsigned)(y0<y1?y1-y0:y0-y1);
    return v;
}
/* The stored rectangle is independent of the active capture mode. */
static inline int layout_has_region(VtcLayout v){return layout_valid(v)&&v.w!=0;}
static inline VtcLayout layout_capture(VtcLayout saved,int use_region){
    if(!use_region||!layout_has_region(saved))saved.x=saved.y=saved.w=saved.h=0;
    return saved;
}
/* 4 region control, 5 region selection. During selection all new touches
   belong to the plugin; game-owned gestures retain their original owner. */
static inline unsigned layout_owner(VtcLayout v,unsigned old,int x,int y,int visible,int panel,int selecting){
    if(old)return old;
    if(!visible)return 1;
    if(vtc_inside(x,y,v.bx,v.by,VTC_BUTTON_W,VTC_BUTTON_H))return 2;
    if(vtc_inside(x,y,v.bx+11,v.by+VTC_REGION_OFFSET,VTC_REGION_SIZE,VTC_REGION_SIZE))return 4;
    if(selecting)return 5;
    if(panel&&vtc_inside(x,y,VTC_PANEL_X,VTC_PANEL_Y,VTC_PANEL_W,VTC_PANEL_H))return 3;
    return 1;
}
#endif
