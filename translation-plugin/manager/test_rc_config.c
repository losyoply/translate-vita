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
    /* Repeated kernel sections are legal; keep every unrelated byte and
     * append the new core only after the final kernel plugin. */
    const char multi[]="# first\r\n*KERNEL\r\nfirst.skprx\r\n# second\n*KERNEL\nsecond.skprx\n*main\nother.suprx\n*ALL\ncommon.suprx\n";
    const char multi_expected[]="# first\r\n*KERNEL\r\nfirst.skprx\r\n# second\n*KERNEL\nsecond.skprx\n" VT_RC_CORE "\n*main\nother.suprx\n*ALL\ncommon.suprx\n";
    assert(!rc_kernel_render(multi,sizeof(multi)-1,a,sizeof(a),&n,&changed)&&changed&&n==sizeof(multi_expected)-1&&!memcmp(a,multi_expected,n));
    assert(!rc_kernel_render(a,n,b,sizeof(b),&m,&changed)&&!changed&&m==n&&!memcmp(a,b,n));
    const char separated[]="*KERNEL\nfirst.skprx\n*main\nother.suprx\n*KERNEL\nsecond.skprx";
    const char separated_expected[]="*KERNEL\nfirst.skprx\n*main\nother.suprx\n*KERNEL\nsecond.skprx\n" VT_RC_CORE "\n";
    assert(!rc_kernel_render(separated,sizeof(separated)-1,a,sizeof(a),&n,&changed)&&changed&&n==sizeof(separated_expected)-1&&!memcmp(a,separated_expected,n));
    const char early[]="*KERNEL\nux0:data/vitatranslate_offline_broker.i4.skprx\nfirst.skprx\n*KERNEL\nsecond.skprx\n";
    const char early_expected[]="*KERNEL\n" VT_RC_CORE "\nfirst.skprx\n*KERNEL\nsecond.skprx\n";
    assert(!rc_kernel_render(early,sizeof(early)-1,a,sizeof(a),&n,&changed)&&changed&&n==sizeof(early_expected)-1&&!memcmp(a,early_expected,n));
    const char late[]="*KERNEL\nfirst.skprx\n*KERNEL\nux0:data/vitatranslate_offline_broker.i4.skprx\nsecond.skprx\n";
    const char late_expected[]="*KERNEL\nfirst.skprx\n*KERNEL\n" VT_RC_CORE "\nsecond.skprx\n";
    assert(!rc_kernel_render(late,sizeof(late)-1,a,sizeof(a),&n,&changed)&&changed&&n==sizeof(late_expected)-1&&!memcmp(a,late_expected,n));
    const char split_dup[]="*KERNEL\n" VT_RC_CORE "\n*KERNEL\nux0:data/vitatranslate_offline_broker.i4.skprx\n";
    assert(rc_kernel_render(split_dup,sizeof(split_dup)-1,a,sizeof(a),&n,&changed)<0);
    const char halt[]="*KERNEL\nfirst.skprx\n*!KERNEL\nsecond.skprx\n";
    assert(rc_kernel_render(halt,sizeof(halt)-1,a,sizeof(a),&n,&changed)<0);
    assert(rc_kernel_render(multi,sizeof(multi)-1,a,sizeof(multi)-1,&n,&changed)<0);
    puts("RC migration: repeated kernel sections, in-place upgrade, exact unrelated bytes, idempotence, duplicate/outside/missing/invalid kernel rejection PASS");return 0;
}
