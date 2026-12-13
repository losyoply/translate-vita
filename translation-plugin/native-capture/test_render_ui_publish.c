#include "render_ui_publish.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <sched.h>

static VtcUiPublication p;
static unsigned done;
static VtcUiSnapshot sample(unsigned i){
    VtcUiSnapshot s={.layout={i%800,i%400,0,0,0,0},.prefs=PREF_DEFAULT,
        .menu=i&1u,.selecting=(i>>1)&1u,.epoch=i,.stamp=(uint64_t)i*17u,.valid=1};
    s.draft=s.layout;s.prefs.font=16+i%21;return s;
}
static void check(VtcUiSnapshot s){
    VtcUiSnapshot expected=sample(s.epoch);
    assert(s.valid&&s.layout.bx==expected.layout.bx&&s.layout.by==expected.layout.by);
    assert(s.draft.bx==expected.draft.bx&&s.prefs.font==expected.prefs.font);
    assert(s.menu==expected.menu&&s.selecting==expected.selecting&&s.stamp==expected.stamp);
}
static void *produce(void *unused){
    (void)unused;
    for(unsigned i=1;i<=500000;i++){VtcUiSnapshot s=sample(i);vt_ui_publish(&p,&s);}
    __atomic_store_n(&done,1,__ATOMIC_RELEASE);return 0;
}
int main(void){
    VtcUiSnapshot s;
    assert(!vt_ui_read(&p,&s));
    s=sample(123);vt_ui_publish(&p,&s);
    unsigned pinned;assert(vt_ui_pin(&p,&pinned));
    for(unsigned i=0;i<10000;i++){s=sample(i);vt_ui_publish(&p,&s);}
    assert(p.slot[pinned].epoch==123);check(p.slot[pinned]);
    vt_ui_unpin(&p);
    assert(vt_ui_read(&p,&s)&&s.epoch==9999);check(s);
    s.valid=0;vt_ui_publish(&p,&s);assert(!vt_ui_read(&p,&s));
    s=sample(0);vt_ui_publish(&p,&s);
    pthread_t t;assert(!pthread_create(&t,0,produce,0));
    unsigned n=0,miss=0;
    do{if(vt_ui_read(&p,&s)){check(s);n++;}else miss++;}while(!__atomic_load_n(&done,__ATOMIC_ACQUIRE));
    assert(!pthread_join(t,0));assert(vt_ui_read(&p,&s)&&s.epoch==500000);check(s);
    printf("UI publication: pinned slot stable, invalid state rejected, concurrent coherent reads=%u bounded retries exhausted=%u PASS\n",n,miss);
    return 0;
}
