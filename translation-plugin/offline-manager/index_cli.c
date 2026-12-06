/* Desktop CLI for the exact same importer/format as the PSV manager.
 * The caller places an original in ROOT/import. No source is modified. */
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "import_job.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
int main(int argc,char **argv){
    if(argc!=4){fprintf(stderr,"Usage: vt-offline-index ROOT TITLE_ID SOURCE_BASENAME\nPlace source in ROOT/import first.\n");return 2;}
    VouImportJob j={0};struct timespec ts;if(clock_gettime(CLOCK_REALTIME,&ts))return 1;
    uint64_t id=(uint64_t)ts.tv_sec*1000000000u+(unsigned)ts.tv_nsec;
    if(!vou_job_prepare(&j,argv[1],argv[2],argv[3],id)){fprintf(stderr,"Invalid arguments\n");return 2;}
    vou_job_run(&j);if(vou_job_state(&j)!=VOU_JOB_OK){fprintf(stderr,"Import failed: %d detail %d\n",j.result,j.detail);return 1;}
    printf("Imported %u rows\n%s/index.sqlite\n",j.rows,j.published);return 0;
}
