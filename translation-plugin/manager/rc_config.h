/* Release-candidate migration: one versioned core in *KERNEL; only our
 * known paths are migrated. All other plugin/config bytes are preserved. */
#ifndef VT_RC_CONFIG_H
#define VT_RC_CONFIG_H
#include "config_edit.h"
#define VT_RC_CORE_PREFIX "ur0:tai/vitatranslate_offline_broker_r"
#ifdef VTC_RELEASE_ID
#define VT_RC_CORE VT_RC_CORE_PREFIX VTC_RELEASE_ID ".skprx"
#elif defined(VTC_RELEASE_PRE2)
#define VT_RC_CORE "ur0:tai/vitatranslate_offline_broker_v11.skprx"
#elif defined(VTC_RELEASE_PRE1)
#define VT_RC_CORE "ur0:tai/vitatranslate_offline_broker_v10.skprx"
#else
#define VT_RC_CORE "ur0:tai/vitatranslate_offline_broker_v09.skprx"
#endif
static inline int rc_core_line(const char *s,size_t n){
    if(release_path(s,n,VT_RC_CORE_PREFIX,".skprx"))return 1;
    const char *paths[]={VT_RC_CORE,"ur0:tai/vitatranslate_offline_broker_v11.skprx","ur0:tai/vitatranslate_offline_broker_v10.skprx","ur0:tai/vitatranslate_offline_broker_v09.skprx","ux0:data/vitatranslate_offline_broker.i4.skprx","ux0:data/vitatranslate_offline_broker.v6a.skprx","ur0:tai/vitatranslate_offline_broker.skprx"};
    for(unsigned i=0;i<sizeof(paths)/sizeof(*paths);i++)if(strlen(paths[i])==n&&!memcmp(s,paths[i],n))return 1;
    return 0;
}
static inline int rc_kernel_render(const char *in,size_t len,char *out,size_t cap,size_t *used,int *changed){
    unsigned sections=0,cores=0;int kernel=0,emitted=0;*used=0;*changed=0;
    if(!len||len>VTC_CONFIG_MAX||memchr(in,0,len))return -1;
    for(size_t pos=0;pos<len;){
        size_t end=pos;while(end<len&&in[end]!='\n')end++;if(end<len)end++;
        const char *s=in+pos;size_t n=end-pos;trim_span(&s,&n);
        if(n&&s[0]=='*'){
            if(kernel&&!emitted){if(*used&&out[*used-1]!='\n'&&append_bytes(out,cap,used,"\n",1)<0)return -1;if(append_bytes(out,cap,used,VT_RC_CORE "\n",sizeof(VT_RC_CORE))<0)return -1;emitted=1;*changed=1;}
            kernel=n==7&&!memcmp(s,"*KERNEL",7);if(kernel&&++sections!=1)return -1;
        }
        if(rc_core_line(s,n)){
            if(!kernel||++cores!=1)return -1;
            if(n==strlen(VT_RC_CORE)&&!memcmp(s,VT_RC_CORE,n)){if(append_bytes(out,cap,used,in+pos,end-pos)<0)return -1;}
            else {if(append_bytes(out,cap,used,VT_RC_CORE "\n",sizeof(VT_RC_CORE))<0)return -1;*changed=1;}
            emitted=1;
        }else if(append_bytes(out,cap,used,in+pos,end-pos)<0)return -1;
        pos=end;
    }
    if(!sections)return -1; /* Do not guess a malformed boot config. */
    if(kernel&&!emitted){if(*used&&out[*used-1]!='\n'&&append_bytes(out,cap,used,"\n",1)<0)return -1;if(append_bytes(out,cap,used,VT_RC_CORE "\n",sizeof(VT_RC_CORE))<0)return -1;*changed=1;}
    return 0;
}
#endif
