#include <assert.h>
#include <stdio.h>
#include "rc_config.h"
int main(void){
    const char in[]="# keep\r\n*KERNEL\r\nother.skprx\r\n*main\nother.suprx\n*PCSG01157\nux0:data/vitatranslate_offline_trial.suprx\n*PCSG00992\n";
    const char expected[]="# keep\r\n*KERNEL\r\nother.skprx\r\n" VT_RC_CORE "\n*main\nother.suprx\n*PCSG01157\n" VTC_PLUGIN "\n*PCSG00992\n";
    VtcGame games[]={{"PCSG01157",0},{"PCSG00992",0}};char a[2048],b[2048];size_t n,m;int changed;
    assert(!config_scan(in,sizeof(in)-1,games,2)&&games[0].enabled&&!games[1].enabled);
    assert(!config_render(in,sizeof(in)-1,games,2,a,sizeof(a),&n));
    assert(!rc_kernel_render(a,n,b,sizeof(b),&m,&changed)&&changed&&m==sizeof(expected)-1&&!memcmp(b,expected,m));
    assert(!rc_kernel_render(b,m,a,sizeof(a),&n,&changed)&&!changed&&n==m&&!memcmp(a,b,n));
    const char dup[]="*KERNEL\n" VT_RC_CORE "\nux0:data/vitatranslate_offline_broker.i4.skprx\n";
    assert(rc_kernel_render(dup,sizeof(dup)-1,a,sizeof(a),&n,&changed)<0);
    const char outside[]="*KERNEL\n*main\n" VT_RC_CORE "\n";assert(rc_kernel_render(outside,sizeof(outside)-1,a,sizeof(a),&n,&changed)<0);
    const char no[]="*main\n";assert(rc_kernel_render(no,sizeof(no)-1,a,sizeof(a),&n,&changed)<0);
    const char legacy[]="*KERNEL\nux0:data/vitatranslate_offline_broker.i4.skprx\n*main\n";assert(!rc_kernel_render(legacy,sizeof(legacy)-1,a,sizeof(a),&n,&changed)&&changed&&n==strlen("*KERNEL\n" VT_RC_CORE "\n*main\n"));
    puts("RC migration: old user/core paths, exact unrelated bytes, idempotence, duplicate/outside/missing kernel rejection PASS");return 0;
}
