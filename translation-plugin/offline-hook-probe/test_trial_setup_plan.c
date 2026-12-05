#include <assert.h>
#include <stdio.h>
#include "trial_setup_plan.h"
int main(void){
    const char src[]="# preserve\r\n*KERNEL\r\nur0:tai/a.skprx\r\n*PCSG01157\r\n  " VTC_PLUGIN "\t\r\n*PCSG00992\n" VTC_PLUGIN "\n";
    const char expected[]="# preserve\r\n*KERNEL\r\nur0:tai/a.skprx\r\n*PCSG01157\r\n  " VTP_PATH "\t\r\n*PCSG00992\n" VTC_PLUGIN "\n";
    char out[1024],back[1024];size_t n,m;
    assert(vtp_config_plan(src,sizeof(src)-1,1,out,sizeof(out),&n)==1&&n==sizeof(expected)-1&&!memcmp(out,expected,n));
    assert(vtp_config_plan(out,n,1,back,sizeof(back),&m)==0&&m==n&&!memcmp(out,back,n));
    assert(vtp_config_plan(out,n,0,back,sizeof(back),&m)==1&&m==sizeof(src)-1&&!memcmp(src,back,m));
    assert(vtp_config_plan(src,sizeof(src)-1,0,out,sizeof(out),&n)==0);
    const char old[]="*PCSG01157\n" VTP_OLD_PROBE "\n" VTC_PLUGIN "\n";
    const char active[]="*PCSG01157\n" VTP_PATH "\n";
    const char normal[]="*PCSG01157\n" VTC_PLUGIN "\n";
    assert(vtp_config_plan(old,sizeof(old)-1,1,out,sizeof(out),&n)==1&&n==sizeof(active)-1&&!memcmp(out,active,n));
    assert(vtp_config_plan(old,sizeof(old)-1,0,out,sizeof(out),&n)==1&&n==sizeof(normal)-1&&!memcmp(out,normal,n));
    const char both[]="*PCSG01157\n" VTC_PLUGIN "\n" VTP_PATH "\n";
    const char global[]="*ALL\n" VTC_PLUGIN "\n*PCSG01157\n" VTC_PLUGIN "\n";
    const char dup[]="*PCSG01157\n" VTC_PLUGIN "\n*PCSG01157\n";
    const char misplaced[]="*PCSG00992\n" VTP_PATH "\n*PCSG01157\n" VTC_PLUGIN "\n";
    const char legacy[]="*PCSG01157\nux0:data/psv_translate_capture_v07.suprx\n";
    const char missing[]="*PCSG01157\n";
    assert(vtp_config_plan(both,sizeof(both)-1,1,out,sizeof(out),&n)<0);
    assert(vtp_config_plan(global,sizeof(global)-1,1,out,sizeof(out),&n)<0);
    assert(vtp_config_plan(dup,sizeof(dup)-1,1,out,sizeof(out),&n)<0);
    assert(vtp_config_plan(misplaced,sizeof(misplaced)-1,0,out,sizeof(out),&n)<0);
    assert(vtp_config_plan(legacy,sizeof(legacy)-1,1,out,sizeof(out),&n)<0);
    assert(vtp_config_plan(missing,sizeof(missing)-1,1,out,sizeof(out),&n)<0);
    assert(vtp_config_plan(src,sizeof(src)-1,1,out,10,&n)<0);
    puts("trial-setup: exact swap, roundtrip, old probe cleanup and refusal PASS (13 assertions)");
    return 0;
}
