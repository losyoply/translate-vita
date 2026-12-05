/* Local-only real-pack test, using the same embedded engine and VFS as Vita.
 * Caller supplies an isolated temporary root and source name. */
#include "import_job.h"
#include "../offline-db/index.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
int main(int argc,char **argv){
    if(argc!=3)return 2;
    VouImportJob j={0};if(!vou_job_prepare(&j,argv[1],"PCSG01157",argv[2],1))return 2;
    clock_t start=clock();vou_job_run(&j);
    printf("state=%u result=%d detail=%08x rows=%u cpu_s=%.3f peak_sqlite_bytes=%lld\n",vou_job_state(&j),j.result,(unsigned)j.detail,vou_job_rows(&j),(double)(clock()-start)/CLOCKS_PER_SEC,(long long)sqlite3_memory_highwater(0));
    printf("elapsed_ms=%u total=%u reads=%llu writes=%llu read_bytes=%llu write_bytes=%llu syncs=%llu sync_us=%llu peak=%llu\n",j.elapsed_ms,j.total,(unsigned long long)j.read_calls,(unsigned long long)j.write_calls,(unsigned long long)j.read_bytes,(unsigned long long)j.write_bytes,(unsigned long long)j.sync_calls,(unsigned long long)j.sync_us,(unsigned long long)j.peak_bytes);
    if(vou_job_state(&j)!=VOU_JOB_OK)return 1;
    char p[1024];snprintf(p,sizeof(p),"%s/index.sqlite",j.published);
    VtoIndex x={0};if(vto_open(&x,p,"PCSG01157")!=VTO_EXACT)return 1;
    const char *k="ねぇ、待って～！";char out[VTO_TEXT_MAX+1];size_t n;
    int rc=vto_lookup(&x,k,strlen(k),out,sizeof(out),&n);vto_close(&x);
    printf("lookup=%d bytes=%zu index=%s\n",rc,n,p);
    return rc==VTO_EXACT?0:1;
}
