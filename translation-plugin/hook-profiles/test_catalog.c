#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "hook_catalog.h"
#include "hook_profile.h"
static unsigned char archive[128*1024];
static VjoHookProfile profile;
static unsigned bytes;
static int rd(void *ud,void *dst,unsigned n,uint32_t off){(void)ud;if(off>bytes||n>bytes-off)return -1;memcpy(dst,archive+off,n);return (int)n;}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);bytes=(unsigned)fread(archive,1,sizeof(archive),f);assert(feof(f)&&!fclose(f));
    unsigned count=sizeof(vt_hook_entries)/sizeof(vt_hook_entries[0]),candidates=0;
    for(unsigned i=0;i<count;i++){
        const VtHookEntry *e=&vt_hook_entries[i];assert(vt_hook_find(e->title)==e);
        int n=vjo_hook_profile_read(rd,0,bytes,e->title,profile.raw,sizeof(profile.raw));assert(n>0);
        assert(vjo_hook_profile_parse(&profile,e->title,(unsigned)n));unsigned ported=0;
        for(unsigned j=0;j<profile.nl;j++)ported+=!!profile.luna[j].ported;
        assert(ported==e->ported&&profile.nv==e->verified);candidates+=!!(ported||profile.nv);
        profile.raw[n-1]^=1;assert(!vjo_hook_profile_parse(&profile,e->title,(unsigned)n));vjo_hook_profile_clear();
    }
    assert(!vt_hook_find("PCSG99999")&&!vt_hook_find("../evil!!"));
    assert(vjo_hook_profile_read(rd,0,bytes,"PCSG99999",profile.raw,sizeof(profile.raw))==0);
    assert(vjo_hook_profile_read(rd,0,12,"PCSG00992",profile.raw,sizeof(profile.raw))<0);
    assert(vt_hook_find("PCSG00992")&&vt_hook_find("PCSG01157"));
    printf("Rubi archive: all %u records parsed, %u candidate titles, every corrupted profile rejected PASS\n",count,candidates);return 0;
}
