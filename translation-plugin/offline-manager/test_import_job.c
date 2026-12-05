#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "import_job.h"
#include "../offline-db/index.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static void put(const char *p,const char *s){FILE *f=fopen(p,"wb");assert(f);assert(fwrite(s,1,strlen(s),f)==strlen(s));assert(!fclose(f));}
static void same(const char *p,const char *s){FILE *f=fopen(p,"rb");char b[256]={0};assert(f);assert(fread(b,1,sizeof(b),f)==strlen(s));assert(!memcmp(b,s,strlen(s)));assert(!fclose(f));}
int main(void){
    char root[]="/tmp/vou-job-XXXXXX";assert(mkdtemp(root));assert(vou_make_dirs(root));
    char src[768],dst[768],dir[768],pending[768];snprintf(src,sizeof(src),"%s/import/test.json",root);
    const char *original="{\"あ\":\"甲\",\"い\":\"乙\",\"あ\":\"甲\",\"い\":\"丙\",\"い\":\"乙\"}";put(src,original);
    VouImportJob j={0};assert(!vou_job_prepare(&j,root,"PCSG01157","../x.json",1));
    assert(vou_job_prepare(&j,root,"PCSG01157","test.json",1));assert(!vou_job_prepare(&j,root,"PCSG01157","test.json",2));
    vou_job_run(&j);assert(vou_job_state(&j)==VOU_JOB_OK&&vou_job_rows(&j)==5);same(src,original);
    snprintf(dir,sizeof(dir),"%s/index/PCSG01157/p0000000000000001",root);assert(!strcmp(dir,j.published));
    snprintf(dst,sizeof(dst),"%s/index/PCSG01157/p0000000000000001/index.sqlite",root);
    VtoIndex x={0};assert(vto_open(&x,dst,"PCSG01157")==VTO_EXACT);char out[64];size_t n;
    assert(vto_lookup(&x,"あ",strlen("あ"),out,sizeof(out),&n)==VTO_EXACT&&!strcmp(out,"甲"));assert(vto_lookup(&x,"い",strlen("い"),out,sizeof(out),&n)==VTO_AMBIGUOUS);vto_close(&x);
    assert(vou_job_prepare(&j,root,"PCSG01157","test.json",1));vou_job_run(&j);assert(vou_job_state(&j)==VOU_JOB_FAIL);same(src,original);
    assert(vou_job_prepare(&j,root,"PCSG01157","test.json",2));vou_job_cancel(&j);vou_job_run(&j);assert(vou_job_state(&j)==VOU_JOB_CANCEL);
    snprintf(pending,sizeof(pending),"%s/index/PCSG01157/.pending-0000000000000002",root);assert(access(pending,F_OK)<0);
    put(src,"{\"a\":\"b\",\"c\":null}");assert(vou_job_prepare(&j,root,"PCSG01157","test.json",3));vou_job_run(&j);assert(vou_job_state(&j)==VOU_JOB_FAIL);
    snprintf(pending,sizeof(pending),"%s/index/PCSG01157/.pending-0000000000000003",root);assert(access(pending,F_OK)<0);
    same(src,"{\"a\":\"b\",\"c\":null}");assert(vto_open(&x,dst,"PCSG01157")==VTO_EXACT);vto_close(&x);
    assert(!unlink(dst)&&!rmdir(dir)&&!unlink(src));snprintf(dir,sizeof(dir),"%s/index/PCSG01157",root);assert(!rmdir(dir));snprintf(dir,sizeof(dir),"%s/index",root);assert(!rmdir(dir));snprintf(dir,sizeof(dir),"%s/import",root);assert(!rmdir(dir)&&!rmdir(root));
    puts("import job: binding, publish/reopen, original preservation, collision, cancellation, malformed rollback PASS");return 0;
}
