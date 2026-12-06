#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "rule_store.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static unsigned char data[1024];static unsigned bytes;
static void write_file(const char *p,const unsigned char *buf,unsigned n){FILE *f=fopen(p,"wb");assert(f&&fwrite(buf,1,n,f)==n&&!fclose(f));}
static void equal_file(const char *p,const unsigned char *buf,unsigned n){unsigned char check[1025];FILE *f=fopen(p,"rb");assert(f&&fread(check,1,sizeof(check),f)==n&&!memcmp(check,buf,n)&&!fclose(f));}
int main(int argc,char **argv){assert(argc==3);char root[]="/tmp/vt-rule-XXXXXX",p[512],s[512];assert(mkdtemp(root));FILE *f=fopen(argv[2],"rb");assert(f);bytes=(unsigned)fread(data,1,sizeof(data),f);assert(feof(f)&&!fclose(f));
    assert(vou_rule_builtin_status(root)==0&&vou_rule_install_builtin(root,argv[1])&&vou_rule_builtin_status(root)==1&&vou_rule_install_builtin(root,argv[1]));
    snprintf(s,sizeof(s),"%s/import/PCSG00992.vjhook",root);write_file(s,data,bytes);assert(vou_rule_custom_status(root,"PCSG00992")==0);assert(vou_rule_import_custom(root,"PCSG00992",1)&&vou_rule_custom_status(root,"PCSG00992")==1);equal_file(s,data,bytes);
    snprintf(p,sizeof(p),"%s/import/PCSG01157.vjhook",root);write_file(p,data,bytes);assert(!vou_rule_import_custom(root,"PCSG01157",2)&&vou_rule_custom_status(root,"PCSG01157")==0);
    data[bytes-1]^=1;write_file(s,data,bytes);assert(!vou_rule_import_custom(root,"PCSG00992",3)&&vou_rule_custom_status(root,"PCSG00992")==1);data[bytes-1]^=1;
    assert(vou_rule_disable_custom(root,"PCSG00992",4)&&vou_rule_custom_status(root,"PCSG00992")==0);snprintf(p,sizeof(p),"%s/hooks/custom/PCSG00992.vjhook.0000000000000004.bak",root);equal_file(p,data,bytes);
    write_file(s,data,bytes);assert(vou_rule_import_custom(root,"PCSG00992",5)&&vou_rule_custom_status(root,"PCSG00992")==1);equal_file(s,data,bytes);
    const char *paths[]={"import/PCSG00992.vjhook","import/PCSG01157.vjhook","hooks/custom/PCSG00992.vjhook","hooks/custom/PCSG00992.vjhook.0000000000000004.bak","hooks/profiles.vjhp"};for(unsigned i=0;i<5;i++){snprintf(p,sizeof(p),"%s/%s",root,paths[i]);assert(!unlink(p));}
    const char *dirs[]={"hooks/custom","hooks","import"};for(unsigned i=0;i<3;i++){snprintf(p,sizeof(p),"%s/%s",root,dirs[i]);assert(!rmdir(p));}assert(!rmdir(root));puts("rule store: archive digest, custom install, wrong title/corruption rejected, original retained, disable backup and reinstall PASS");return 0;
}
