#ifndef VTC_TRIAL_SETUP_PLAN_H
#define VTC_TRIAL_SETUP_PLAN_H
#include "../manager/config_edit.h"
#define VTP_PATH "ux0:data/vitatranslate_offline_trial.suprx"
#define VTP_OLD_PROBE "ux0:data/vitatranslate_offline_probe.suprx"
#define VTP_SECTION "*PCSG01157"
/* Only swap the exact original capture path in the intended title section.
 * Preserve whitespace, line endings, unrelated games and system entries.
 * A lingering old probe must be disabled, not stacked with the trial. */
static inline int vtp_config_plan(const char *in,size_t len,int enable,char *out,size_t cap,size_t *used){
    if(!in||!out||!used||!len||len>VTC_CONFIG_MAX||memchr(in,0,len))return -1;
    size_t pos=0;unsigned sections=0,normal=0,trial=0,probe=0;int target=0,global=1,changed=0;
    *used=0;
    while(pos<len){
        size_t end=pos;while(end<len&&in[end]!='\n')end++;if(end<len)end++;
        const char *s=in+pos;size_t n=end-pos;trim_span(&s,&n);
        if(n&&s[0]=='*'){
            target=n==sizeof(VTP_SECTION)-1&&!memcmp(s,VTP_SECTION,n);
            global=n!=10||!memcmp(s+1,"NPXS",4);
            if(target&&++sections!=1)return -1;
        }else if(n==sizeof(VTP_OLD_PROBE)-1&&!memcmp(s,VTP_OLD_PROBE,n)){
            if(!target||++probe!=1)return -1;
            changed=1;pos=end;continue;
        }else if(n==sizeof(VTP_PATH)-1&&!memcmp(s,VTP_PATH,n)){
            if(!target||++trial!=1)return -1;
            if(!enable){
                if(append_bytes(out,cap,used,in+pos,s-(in+pos))||append_bytes(out,cap,used,VTC_PLUGIN,sizeof(VTC_PLUGIN)-1)||append_bytes(out,cap,used,s+n,in+end-(s+n)))return -1;
                changed=1;pos=end;continue;
            }
        }else if(own_plugin(s,n)){
            if(global)return -1;
            if(target){
                if(n!=sizeof(VTC_PLUGIN)-1||memcmp(s,VTC_PLUGIN,n)||++normal!=1)return -1;
                if(enable){
                    if(append_bytes(out,cap,used,in+pos,s-(in+pos))||append_bytes(out,cap,used,VTP_PATH,sizeof(VTP_PATH)-1)||append_bytes(out,cap,used,s+n,in+end-(s+n)))return -1;
                    changed=1;pos=end;continue;
                }
            }
        }
        if(append_bytes(out,cap,used,in+pos,end-pos))return -1;
        pos=end;
    }
    if(sections!=1||normal+trial!=1)return -1;
    return changed;
}
#endif
