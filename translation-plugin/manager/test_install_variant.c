#include <assert.h>
#include <stdio.h>
#include "config_edit.h"
#include "install_variant.h"
int main(void){
    assert(vt_install_variant(0,0,0)==VT_INSTALL_OFFLINE);
    assert(vt_install_variant(1,0,0)==VT_INSTALL_PAIRED);
    assert(vt_install_variant(0,2,1)==VT_INSTALL_KEEP_AI);
    assert(vt_install_variant(0,1,1)==VT_INSTALL_BLOCK);
    assert(vt_install_variant(0,2,0)==VT_INSTALL_BLOCK);
    assert(vt_install_variant(-1,0,0)==VT_INSTALL_BLOCK);
    const char in[]="# keep\n*KERNEL\nother.skprx\n*PCSG01157\n" VTC_PLUGIN_OFFLINE "\nother.suprx\n*PCSG00992\n";
    const char paired[]="# keep\n*KERNEL\nother.skprx\n*PCSG01157\n" VTC_PLUGIN "\nother.suprx\n*PCSG00992\n";
    VtcGame g[]={{"PCSG01157",0},{"PCSG00992",0}};char out[1024];size_t n;
    assert(!config_scan(in,sizeof(in)-1,g,2)&&g[0].enabled&&!g[1].enabled);
    assert(!config_render_for(in,sizeof(in)-1,g,2,out,sizeof(out),&n,VTC_PLUGIN)&&n==sizeof(paired)-1&&!memcmp(out,paired,n));
    assert(!config_scan(paired,sizeof(paired)-1,g,2)&&g[0].enabled&&!g[1].enabled);
    assert(!config_render_for(paired,sizeof(paired)-1,g,2,out,sizeof(out),&n,VTC_PLUGIN_OFFLINE)&&n==sizeof(in)-1&&!memcmp(out,in,n));
    assert(config_render_for(in,sizeof(in)-1,g,2,out,sizeof(out),&n,"ux0:data/other.suprx")<0);
    puts("offline and AI install variants, retained AI, one plugin per game, exact unrelated bytes PASS");return 0;
}
