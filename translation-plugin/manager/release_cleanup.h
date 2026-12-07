/* GPL-3.0. Conservative cleanup policy. Only exact project-owned payload
 * names, never user data, configs, backups, staging or other plugins. */
#ifndef VT_RELEASE_CLEANUP_H
#define VT_RELEASE_CLEANUP_H
#include "rc_config.h"
static inline int vt_cleanup_owned(const char *path){
    size_t n=strlen(path);
    return own_plugin(path,n)||rc_core_line(path,n);
}
/* Match the manager's existing taiHEN selection rule. A directory in
 * place of config.txt is not a configuration file. Only an inactive
 * absent/directory config may be treated as empty; I/O errors block GC. */
static inline int vt_cleanup_config_kind_ok(int kind,int active){
    return kind==1||(!active&&kind==0);
}
static inline int vt_cleanup_active_ok(int ux_kind,int ur_kind,int active_ux){
    if(ux_kind<0||ur_kind<0)return 0;
    return active_ux?ux_kind==1:ux_kind==0&&ur_kind==1;
}
static inline unsigned char vt_cleanup_fold(unsigned char c){
    return c>='A'&&c<='Z'?(unsigned char)(c+('a'-'A')):c;
}
static inline int vt_cleanup_referenced(const char *config,size_t n,const char *path){
    const char *name=strrchr(path,'/');name=name?name+1:path;
    size_t len=strlen(name);
    if(!len||n<len)return 0;
    /* FAT and alternate path spellings can refer to the same filename.
     * Be conservative even about comments and unfamiliar syntax. */
    for(size_t i=0;i<=n-len;i++){
        size_t j=0;while(j<len&&vt_cleanup_fold((unsigned char)config[i+j])==vt_cleanup_fold((unsigned char)name[j]))j++;
        if(j==len)return 1;
    }
    return 0;
}
static inline int vt_cleanup_eligible(const char *path,const char *a,size_t an,const char *b,size_t bn,int verified){
    if(!verified||!vt_cleanup_owned(path))return 0;
    if(!strcmp(path,VTC_PLUGIN)||!strcmp(path,VTC_PLUGIN_OFFLINE)||!strcmp(path,VT_RC_CORE))return 0;
    return !vt_cleanup_referenced(a,an,path)&&!vt_cleanup_referenced(b,bn,path);
}
#endif
