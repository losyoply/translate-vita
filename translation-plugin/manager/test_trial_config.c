#include <assert.h>
#include <stdio.h>
#include "config_edit.h"
int main(void){
    const char input[]="#keep\r\n*KERNEL\r\nother.skprx\r\n*PCSG01157\nux0:data/vitatranslate_offline_trial.suprx\n*PCSA00001\r\nux0:data/psv_translate_capture_v06.suprx\r\n*PCSG00992\nother.suprx\n";
    VtcGame games[]={{"PCSG01157",0},{"PCSA00001",0},{"PCSG00992",0}};unsigned char baseline[]={1,1,0};char out[2048];size_t n;
    assert(config_scan(input,sizeof(input)-1,games,3)==0&&games[0].enabled&&games[1].enabled&&!games[2].enabled);
    games[2].enabled=1;
    assert(config_render_changed(input,sizeof(input)-1,games,baseline,3,out,sizeof(out),&n)==0);
    assert(n==sizeof(input)-1+sizeof(VTC_PLUGIN)&&!memcmp(out,input,sizeof(input)-1)&&!memcmp(out+sizeof(input)-1,VTC_PLUGIN "\n",sizeof(VTC_PLUGIN)));
    assert(config_scan(out,n,games,3)==0&&games[0].enabled&&games[1].enabled&&games[2].enabled);
    puts("trial enable: only changed game section, exact existing bytes preserved PASS");return 0;
}
