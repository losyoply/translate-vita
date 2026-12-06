#ifndef VT_INSTALL_VARIANT_H
#define VT_INSTALL_VARIANT_H
/* Pure state decision: never remove or overwrite a pre-existing pairing. */
enum { VT_INSTALL_BLOCK=-1, VT_INSTALL_OFFLINE=0, VT_INSTALL_PAIRED=1, VT_INSTALL_KEEP_AI=2 };
static inline int vt_install_variant(int has_pair_payload,int installed_pair,int installed_plugin){
    if(has_pair_payload<0||installed_pair<0)return VT_INSTALL_BLOCK;
    if(has_pair_payload)return VT_INSTALL_PAIRED;
    if(!installed_pair)return VT_INSTALL_OFFLINE;
    return installed_pair==2&&installed_plugin?VT_INSTALL_KEEP_AI:VT_INSTALL_BLOCK;
}
#endif
