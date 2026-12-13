#ifndef VT_MENU_CACHE_H
#define VT_MENU_CACHE_H
#include <stdint.h>
#include <stddef.h>
#define VTMC_X 196u
#define VTMC_Y 22u
#define VTMC_W 600u
#define VTMC_MAX_H 496u
#define VTMC_BYTES (VTMC_W*VTMC_MAX_H*4u)
#define VTMC_KEYS 20u
typedef struct {uint32_t words[VTMC_KEYS];} VtmcKey;
typedef struct {VtmcKey key;uint64_t stamp;unsigned valid;} VtmcCache;
/* Clip absolute screen coordinates to the owned, compact menu surface. */
static inline int vtmc_clip(unsigned *x,unsigned *y,unsigned *w,unsigned *h,unsigned height){
    if(!*w||!*h||!height||height>VTMC_MAX_H||*x>=VTMC_X+VTMC_W||*y>=VTMC_Y+height)return 0;
    if(*x<VTMC_X){unsigned d=VTMC_X-*x;if(*w<=d)return 0;*w-=d;*x=VTMC_X;}
    if(*y<VTMC_Y){unsigned d=VTMC_Y-*y;if(*h<=d)return 0;*h-=d;*y=VTMC_Y;}
    *x-=VTMC_X;*y-=VTMC_Y;
    if(*w>VTMC_W-*x)*w=VTMC_W-*x;
    if(*h>height-*y)*h=height-*y;
    return *w&&*h;
}
static inline int vtmc_refresh(const VtmcCache *c,const VtmcKey *k,uint64_t now,uint64_t period){
    if(!c->valid||now<c->stamp||(period&&now-c->stamp>=period))return 1;
    for(unsigned i=0;i<VTMC_KEYS;i++)if(c->key.words[i]!=k->words[i])return 1;
    return 0;
}
static inline int vtmc_blit_bounds(unsigned width,unsigned height,unsigned pitch,unsigned menu_h){
    return menu_h&&menu_h<=VTMC_MAX_H&&width>=VTMC_X+VTMC_W&&height>=VTMC_Y+menu_h&&pitch>=width&&pitch<=2048u;
}
#endif
