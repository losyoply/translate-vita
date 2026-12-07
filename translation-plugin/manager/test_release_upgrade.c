#include <assert.h>
#include <stdio.h>
#define VTC_RELEASE_RC 1
#define VTC_RELEASE_PRE2 1
#define VTC_RELEASE_ID "0123456789abcdef"
#include "rc_config.h"
#include "install_variant.h"

int main(void){
    const char prior_core[]="ur0:tai/vitatranslate_offline_broker_raabbccddeeff0011.skprx";
    const char prior_plugin[]="ux0:data/psv_translate_capture_raabbccddeeff0011-offline.suprx";
    assert(rc_core_line(prior_core,strlen(prior_core)));
    assert(own_plugin(prior_plugin,strlen(prior_plugin)));
    assert(own_plugin(VTC_LEGACY_DIAG,strlen(VTC_LEGACY_DIAG)));
    assert(!own_plugin("ux0:data/psv_translate_capture_rNOTOURS.suprx",strlen("ux0:data/psv_translate_capture_rNOTOURS.suprx")));
    assert(!rc_core_line("ur0:tai/vitatranslate_offline_broker_r000000000000000g.skprx",strlen("ur0:tai/vitatranslate_offline_broker_r000000000000000g.skprx")));
    assert(vt_install_versioned_variant(0,0)==VT_INSTALL_OFFLINE);
    assert(vt_install_versioned_variant(0,2)==VT_INSTALL_OFFLINE);
    assert(vt_install_versioned_variant(1,0)==VT_INSTALL_PAIRED);
    assert(vt_install_versioned_variant(1,2)==VT_INSTALL_PAIRED);
    assert(vt_install_versioned_variant(0,1)==VT_INSTALL_BLOCK);
    assert(vt_install_versioned_variant(-1,2)==VT_INSTALL_BLOCK);
    const char input[]="# unrelated\r\n*KERNEL\r\nother.skprx\r\nur0:tai/vitatranslate_offline_broker_v11.skprx\n*PCSG01157\nux0:data/psv_translate_capture_v11.suprx\nother.suprx\n*PCSG00382\nux0:data/psv_translate_capture_raabbccddeeff0011-offline.suprx\n*PCSG00992\n";
    const char expected[]="# unrelated\r\n*KERNEL\r\nother.skprx\r\n" VT_RC_CORE "\n*PCSG01157\n" VTC_PLUGIN_OFFLINE "\nother.suprx\n*PCSG00382\n" VTC_PLUGIN_OFFLINE "\n*PCSG00992\n";
    VtcGame games[]={{"PCSG01157",0},{"PCSG00992",0}};
    char a[2048],b[2048];size_t n,m;int changed;
    assert(!config_scan(input,sizeof(input)-1,games,2)&&games[0].enabled&&!games[1].enabled);
    assert(!config_render_for(input,sizeof(input)-1,games,2,a,sizeof(a),&n,VTC_PLUGIN_OFFLINE));
    assert(!rc_kernel_render(a,n,b,sizeof(b),&m,&changed)&&changed&&m==sizeof(expected)-1&&!memcmp(b,expected,m));
    assert(!config_scan(b,m,games,2));
    assert(!config_render_for(b,m,games,2,a,sizeof(a),&n,VTC_PLUGIN_OFFLINE));
    assert(!rc_kernel_render(a,n,b,sizeof(b),&m,&changed)&&!changed&&m==sizeof(expected)-1&&!memcmp(b,expected,m));
    const char vnext[]="*KERNEL\nur0:tai/vitatranslate_offline_broker_raabbccddeeff0011.skprx\n*PCSG01157\nux0:data/psv_translate_capture_raabbccddeeff0011.suprx\n";
    assert(!config_scan(vnext,sizeof(vnext)-1,games,2));
    assert(!config_render_for(vnext,sizeof(vnext)-1,games,2,a,sizeof(a),&n,VTC_PLUGIN));
    assert(!rc_kernel_render(a,n,b,sizeof(b),&m,&changed)&&changed);
    assert(m==strlen("*KERNEL\n" VT_RC_CORE "\n*PCSG01157\n" VTC_PLUGIN "\n")&&!memcmp(b,"*KERNEL\n" VT_RC_CORE "\n*PCSG01157\n" VTC_PLUGIN "\n",m));
    const char bad[]="*KERNEL\n*PCSG00382\nux0:data/psv_translate_capture_v11.suprx\nux0:data/psv_translate_capture_v11-offline.suprx\n";
    assert(config_render_for(bad,sizeof(bad)-1,games,2,a,sizeof(a),&n,VTC_PLUGIN)<0);
    const char global[]="*KERNEL\n*ALL\nux0:data/psv_translate_capture_v11.suprx\n";
    assert(config_scan(global,sizeof(global)-1,games,2)<0);
    const char diag[]="*KERNEL\n" VT_RC_CORE "\n*PCSG00866\n" VTC_LEGACY_DIAG "\nur0:tai/InfiniteNet.suprx\n";
    const char diag_expected[]="*KERNEL\n" VT_RC_CORE "\n*PCSG00866\n" VTC_PLUGIN "\nur0:tai/InfiniteNet.suprx\n";
    assert(!config_render_for(diag,sizeof(diag)-1,games,0,a,sizeof(a),&n,VTC_PLUGIN));
    assert(n==sizeof(diag_expected)-1&&!memcmp(a,diag_expected,n));
    puts("Release upgrade: v11 migration, arbitrary prior release IDs, preserved unknown game, AI pairing, idempotence and invalid scope PASS");
    return 0;
}
