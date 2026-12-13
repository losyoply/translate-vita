/* GPL-3.0. Service side owns a read-only index and one reusable reply buffer.
 * Only a trusted manager may bind an index path; game requests carry text
 * and sequence tokens, not a filesystem path. */
#ifndef VTO_SERVICE_WORKER_H
#define VTO_SERVICE_WORKER_H
#include "service.h"
#include "index.h"
typedef struct { VtoIndex db;uint32_t epoch;unsigned ready,fuzzy;char out[VTO_TEXT_MAX+1]; } VtoWorker;
int vto_worker_bind(VtoWorker *,const char *path,const char *title,uint32_t epoch);
void vto_worker_close(VtoWorker *);
int vto_worker_query(VtoWorker *,const VtoRequest *,VtoReply *);
/* -1 cancelled (no usable reply), 0 invalid, 1 reply. Existing ABI unchanged. */
int vto_worker_query_cancel(VtoWorker *,const VtoRequest *,VtoReply *,VtoCancel,void *);
#endif
