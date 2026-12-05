/* Deterministic host integration of the state contract with two independent
 * producers. A simulated stalled AI request waits without the panel lock. */
#include "hybrid_state.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER,gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv=PTHREAD_COND_INITIALIZER;
static int stage;
static VthState s;
static uint8_t panel[PREF_PAGE_BYTES*VTC_PANEL_PAGES],ai_pixels[3072],hook_pixels[3072];
static const VthBitmap bmp={256,96,26,1,sizeof(ai_pixels)};
static void wait_stage(int n){assert(!pthread_mutex_lock(&gate));while(stage<n)assert(!pthread_cond_wait(&cv,&gate));assert(!pthread_mutex_unlock(&gate));}
static void set_stage(int n){assert(!pthread_mutex_lock(&gate));assert(stage<n);stage=n;assert(!pthread_cond_broadcast(&cv));assert(!pthread_mutex_unlock(&gate));}
static void *ai(void *unused){(void)unused;assert(!pthread_mutex_lock(&lock));VthTicket t=vth_ai_manual(&s);assert(t.id);assert(vth_ai_clean(&s,t,1));assert(vth_ai_clean(&s,t,0));assert(!pthread_mutex_unlock(&lock));set_stage(1);
    /* No shared panel lock is held over the simulated network wait. */
    wait_stage(2);assert(!pthread_mutex_lock(&lock));assert(s.shown.source==VTH_HOOK&&panel[0]==0x55);assert(vth_publish(&s,t,bmp,ai_pixels,panel,sizeof(panel)));assert(!pthread_mutex_unlock(&lock));set_stage(3);return 0;}
static void *hook(void *unused){(void)unused;wait_stage(1);assert(!pthread_mutex_lock(&lock));assert(s.pending[VTH_AI].id);assert(vth_dialogue(&s,1));VthTicket t=vth_hook_take(&s,0);assert(vth_publish(&s,t,bmp,hook_pixels,panel,sizeof(panel)));assert(vth_dialogue(&s,2));t=vth_hook_take(&s,0);assert(vth_publish(&s,t,bmp,hook_pixels,panel,sizeof(panel)));assert(!pthread_mutex_unlock(&lock));set_stage(2);
    wait_stage(3);assert(!pthread_mutex_lock(&lock));assert(s.shown.source==VTH_AI&&panel[0]==0xaa);assert(vth_dialogue(&s,3));t=vth_hook_take(&s,0);assert(vth_publish(&s,t,bmp,hook_pixels,panel,sizeof(panel)));assert(!pthread_mutex_unlock(&lock));return 0;}
int main(void){vth_init(&s);assert(vth_configure(&s,VTH_AUTO,1,1,1));memset(ai_pixels,0xaa,sizeof(ai_pixels));memset(hook_pixels,0x55,sizeof(hook_pixels));pthread_t a,h;assert(!pthread_create(&a,0,ai,0));assert(!pthread_create(&h,0,hook,0));assert(!pthread_join(a,0));assert(!pthread_join(h,0));assert(s.shown.source==VTH_HOOK&&panel[0]==0x55&&s.status[VTH_AI]==VTH_OK&&!s.clean);puts("hybrid parallel: Hook progresses during AI wait, later AI then Hook overwrite by valid completion order PASS");return 0;}
