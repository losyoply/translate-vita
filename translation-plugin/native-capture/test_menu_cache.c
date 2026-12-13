#include "menu_cache.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    unsigned x=196,y=22,w=600,h=496;
    assert(vtmc_clip(&x,&y,&w,&h,496)&&x==0&&y==0&&w==600&&h==496);
    x=190;y=20;w=10;h=10;assert(vtmc_clip(&x,&y,&w,&h,496)&&x==0&&y==0&&w==4&&h==8);
    x=790;y=510;w=99;h=99;assert(vtmc_clip(&x,&y,&w,&h,496)&&x==594&&y==488&&w==6&&h==8);
    x=0;y=0;w=10;h=10;assert(!vtmc_clip(&x,&y,&w,&h,496));
    x=796;y=22;w=1;h=1;assert(!vtmc_clip(&x,&y,&w,&h,496));
    assert(vtmc_blit_bounds(960,544,1024,496));assert(!vtmc_blit_bounds(960,544,959,496));
    assert(!vtmc_blit_bounds(960,544,1024,497));assert(!vtmc_blit_bounds(960,517,1024,496));
    VtmcCache c={0};VtmcKey k={0};assert(vtmc_refresh(&c,&k,10,250));
    c.valid=1;c.stamp=10;c.key=k;assert(!vtmc_refresh(&c,&k,259,250));assert(vtmc_refresh(&c,&k,260,250));
    assert(!vtmc_refresh(&c,&k,1000000,0));k.words[19]=1;assert(vtmc_refresh(&c,&k,11,0));
    assert(vtmc_refresh(&c,&c.key,9,0));puts("menu cache: bounds, clipping, invalidation, refresh PASS");return 0;
}
