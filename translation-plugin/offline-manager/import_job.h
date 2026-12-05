/* GPL-3.0. Worker-owned transaction; UI only reads atomic progress fields.
 * A private staging directory is renamed into the catalog after validation.
 * No game plugin configuration or source files are modified. */
#ifndef VOU_IMPORT_JOB_H
#define VOU_IMPORT_JOB_H
#include <stdint.h>
#include "offline_ui.h"
enum { VOU_JOB_IDLE, VOU_JOB_WORK, VOU_JOB_COMMIT, VOU_JOB_OK, VOU_JOB_FAIL, VOU_JOB_CANCEL };
enum { VOU_JOB_DIR=-20,VOU_JOB_SQLITE=-21,VOU_JOB_VERIFY=-22,VOU_JOB_PUBLISH=-23,VOU_JOB_CLEANUP=-24 };
typedef struct {
    unsigned state,rows,total,cancel,elapsed_ms;
    uint64_t read_calls,write_calls,sync_calls,read_bytes,write_bytes,sync_us,peak_bytes;
    int result,detail;
    char title[10],source[VOU_FILE_NAME],root[512],published[768];
    uint64_t token;
} VouImportJob;
/* Called by the UI before starting a single worker; don't overwrite a live job. */
int vou_job_prepare(VouImportJob *,const char *root,const char *title,const char *source,uint64_t token);
void vou_job_run(VouImportJob *);
unsigned vou_job_state(const VouImportJob *);
unsigned vou_job_rows(const VouImportJob *);
void vou_job_cancel(VouImportJob *);
int vou_make_dirs(const char *root);
#endif
