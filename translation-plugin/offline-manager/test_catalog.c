#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "catalog.h"
#include "import_job.h"
#include "../offline-db/index.h"
#include "../offline-db/prefs_record.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static void put(const char *p,const char *s){FILE *f=fopen(p,"wb");assert(f);assert(fwrite(s,1,strlen(s),f)==strlen(s));assert(!fclose(f));}
static void make_pack(VouImportJob *j,const char *root,const char *title,const char *src,uint64_t token){assert(vou_job_prepare(j,root,title,src,token));vou_job_run(j);assert(vou_job_state(j)==VOU_JOB_OK);}
int main(void){
    char root[]="/tmp/vou-catalog-XXXXXX",p[768];assert(mkdtemp(root));assert(vou_make_dirs(root));
    snprintf(p,sizeof(p),"%s/import/a.json",root);put(p,"{\"a\":\"甲\"}");
    snprintf(p,sizeof(p),"%s/import/b.json",root);put(p,"{\"b\":\"乙\",\"c\":\"丙\"}");
    VouImportJob j={0};make_pack(&j,root,"PCSG01157","a.json",1);make_pack(&j,root,"PCSG01157","b.json",2);make_pack(&j,root,"PCSG00001","a.json",3);
    snprintf(p,sizeof(p),"%s/index/PCSG01157/.pending-0000000000000004",root);assert(!mkdir(p,0700));
    snprintf(p,sizeof(p),"%s/index/PCSG01157/p0000000000000005",root);assert(!mkdir(p,0700));
    VouCatalog c;assert(vou_catalog_scan(&c,root,"PCSG01157"));assert(c.count==2&&c.invalid==1&&c.selected==VOU_NONE);assert(c.packs[0].rows==1&&c.packs[1].rows==2&&!strcmp(c.packs[1].source,"b.json"));
    assert(vou_catalog_select(&c,root,"PCSG01157",0));assert(vou_catalog_scan(&c,root,"PCSG01157")&&c.selected==0);
    assert(vou_catalog_select(&c,root,"PCSG01157",1));assert(vou_catalog_scan(&c,root,"PCSG01157")&&c.selected==1);
    snprintf(p,sizeof(p),"%s/index/PCSG01157/selection.b",root);put(p,"torn");assert(vou_catalog_scan(&c,root,"PCSG01157")&&c.selected==0);
    assert(vou_catalog_scan(&c,root,"PCSG00001")&&c.count==1&&c.selected==VOU_NONE);assert(!vou_catalog_select(&c,root,"PCSG01157",0));
    assert(vou_catalog_scan(&c,root,"PCSG99999")&&c.count==0);assert(!vou_catalog_select(&c,root,"PCSG99999",0));
    assert(!vou_pack_id("../evil")&&!vou_pack_id(".pending-0000000000000004"));
    unsigned mode=9,fuzzy=9;assert(vou_policy_get(root,"PCSG01157",&mode,&fuzzy)&&mode==1&&!fuzzy);
    assert(vou_policy_set(root,"PCSG01157",0,0));assert(vou_policy_set(root,"PCSG01157",2,1));assert(vou_policy_get(root,"PCSG01157",&mode,&fuzzy)&&mode==2&&fuzzy);
    assert(vou_policy_get(root,"PCSG00001",&mode,&fuzzy)&&mode==1&&!fuzzy);
    snprintf(p,sizeof(p),"%s/index/PCSG01157/policy.b",root);put(p,"torn");assert(vou_policy_get(root,"PCSG01157",&mode,&fuzzy)&&mode==0&&!fuzzy);
    assert(vou_policy_set(root,"PCSG01157",1,80));assert(vou_policy_get(root,"PCSG01157",&mode,&fuzzy)&&mode==1&&fuzzy==80);assert(!vou_policy_set(root,"PCSG01157",1,49)&&!vou_policy_set(root,"PCSG01157",1,101));
    uint32_t fields[VTP_FIELDS]={880,16,10,20,800,160,48,380,864,144,26,100,0,1,1,0,1,2};
    unsigned char bytes[VTP_BYTES];fields[11]=vtp_fuzzy_override(65);assert(vtp_encode(bytes,1,fields));
    snprintf(p,sizeof(p),"%s/index/PCSG01157/prefs.a",root);FILE *fp=fopen(p,"wb");assert(fp&&fwrite(bytes,1,sizeof(bytes),fp)==sizeof(bytes)&&!fclose(fp));
    assert(vou_policy_get(root,"PCSG01157",&mode,&fuzzy)&&fuzzy==65);
    assert(vou_policy_set(root,"PCSG01157",1,90));assert(vou_policy_get(root,"PCSG01157",&mode,&fuzzy)&&fuzzy==90);
    assert(!unlink(p));
    assert(!vou_policy_set(root,"../evil!!",1,0)&&!vou_policy_set(root,"PCSG01157",9,0));
    const char *files[]={"import/a.json","import/b.json","index/PCSG01157/selection.a","index/PCSG01157/selection.b","index/PCSG01157/policy.a","index/PCSG01157/policy.b","index/PCSG01157/p0000000000000001/index.sqlite","index/PCSG01157/p0000000000000002/index.sqlite","index/PCSG00001/p0000000000000003/index.sqlite"};
    for(unsigned i=0;i<sizeof(files)/sizeof(files[0]);i++){snprintf(p,sizeof(p),"%s/%s",root,files[i]);assert(!unlink(p));}
    const char *dirs[]={"index/PCSG01157/p0000000000000001","index/PCSG01157/p0000000000000002","index/PCSG01157/.pending-0000000000000004","index/PCSG01157/p0000000000000005","index/PCSG00001/p0000000000000003","index/PCSG01157","index/PCSG00001","index","import"};
    for(unsigned i=0;i<sizeof(dirs)/sizeof(dirs[0]);i++){snprintf(p,sizeof(p),"%s/%s",root,dirs[i]);assert(!rmdir(p));}assert(!rmdir(root));
    puts("catalog: existing packs, per-title binding, two-slot selection/policy persistence, torn-write recovery, pending/corrupt filtering PASS");return 0;
}
