#include <assert.h>
#include <stdio.h>
#define VTC_RELEASE_RC 1
#define VTC_RELEASE_PRE2 1
#define VTC_RELEASE_ID "0123456789abcdef"
#include "release_cleanup.h"
int main(void){
    const char a[]="*KERNEL\n" VT_RC_CORE "\n*PCSG01157\n" VTC_PLUGIN "\n";
    const char b[]="# other config\nux0:/data/psv_translate_capture_v11.suprx\n";
    const char *old="ur0:tai/vitatranslate_offline_broker_raabbccddeeff0011.skprx";
    assert(!vt_cleanup_eligible(old,a,strlen(a),b,strlen(b),0));
    assert(vt_cleanup_eligible(old,a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible(VT_RC_CORE,a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible(VTC_PLUGIN,a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible(VTC_PLUGIN_OFFLINE,a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible("ux0:data/psv_translate_capture_v11.suprx",a,strlen(a),b,strlen(b),1));
    const char upper[]="ux0:/DATA/PSV_TRANSLATE_CAPTURE_V11.SUPRX\n";
    assert(!vt_cleanup_eligible("ux0:data/psv_translate_capture_v11.suprx",a,strlen(a),upper,strlen(upper),1));
    /* config_kind uses 0 for absent OR directory, -1 for I/O errors. */
    assert(vt_cleanup_active_ok(0,1,0)&&vt_cleanup_config_kind_ok(0,0));
    assert(vt_cleanup_active_ok(1,0,1)&&vt_cleanup_config_kind_ok(0,0));
    assert(vt_cleanup_active_ok(1,1,1));
    assert(!vt_cleanup_active_ok(1,1,0)); /* ux0 became active */
    assert(!vt_cleanup_active_ok(0,0,0)&&!vt_cleanup_active_ok(-1,1,0));
    assert(!vt_cleanup_active_ok(1,-1,1)&&!vt_cleanup_config_kind_ok(0,1));
    assert(!vt_cleanup_config_kind_ok(-1,0)&&!vt_cleanup_config_kind_ok(-1,1));
    assert(vt_cleanup_eligible("ux0:data/psv_translate_capture_r0011223344556677.suprx",a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible("ur0:tai/config.txt.vt-0011223344556677.bak",a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible("ux0:data/psv_translate_capture_v11.suprx.vt-install-new",a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible("ux0:data/VitaTranslateOffline/index/PCSG01157/index.sqlite",a,strlen(a),b,strlen(b),1));
    assert(!vt_cleanup_eligible("ur0:tai/InfiniteNet.suprx",a,strlen(a),b,strlen(b),1));
    assert(vt_cleanup_eligible(VTC_LEGACY_DIAG,a,strlen(a),b,strlen(b),1));
    puts("Cleanup: verified release required; current, both configs, backup, staging, other plugins and indexes preserved PASS");
}
