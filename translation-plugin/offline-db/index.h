/* GPL-3.0. One immutable-on-use disk index per selected translation file.
 * Worker/service side only. Never call the DB from a game Hook callback. */
#ifndef VTO_INDEX_H
#define VTO_INDEX_H
#include <stddef.h>
#include <stdint.h>
#include "sqlite_abi.h"
#include "text_limits.h"
#define VTO_ROW_MAX 1000000u
#define VTO_CACHE_PAGES 64
typedef enum { VTO_ERROR=-1,VTO_INVALID=-2,VTO_EXISTS=-3,VTO_LIMIT=-4,VTO_CANCELLED=-5,
               VTO_MISS=0,VTO_EXACT=1,VTO_AMBIGUOUS=2 } VtoResult;
typedef int (*VtoProgress)(void *,uint32_t);
typedef void (*VtoTotal)(void *,uint32_t);
typedef int (*VtoCancel)(void *);
typedef struct {sqlite3 *db;sqlite3_stmt *lookup,*insert,*conflict,*norm_insert,*norm_conflict,*norm_lookup,*fuzzy_lookup,*prefix_lookup,*norm_prefix_lookup;unsigned writing,fuzzy_indexed;uint32_t rows;VtoProgress progress;void *progress_ctx;VtoTotal total;} VtoIndex;
/* Create a NEW staging file exclusively. Commit is required before use;
 * the caller must publish the file only on success, and keep the source. */
int vto_create(VtoIndex *,const char *path,const char *title);
/* Only for a newly and exclusively created staging directory, owned by the
 * importer. Vita's storage may reject POSIX exclusive-open flags. */
int vto_create_in_stage(VtoIndex *,const char *path,const char *title);
void vto_progress(VtoIndex *,VtoProgress,void *);
int vto_add(VtoIndex *,const char *key,size_t kn,const char *text,size_t tn);
int vto_finish(VtoIndex *);
int vto_open(VtoIndex *,const char *path,const char *title);
int vto_lookup(VtoIndex *,const char *key,size_t kn,char *out,size_t cap,size_t *n);
/* Exact/normalized then bounded layout variants. Optional resolved buffer
 * must have kn+1 bytes; receives the successful key only on VTO_EXACT. */
int vto_lookup_layout(VtoIndex *,const char *,size_t,char *,size_t,size_t *,char *,size_t *);
/* Strict prefix existence only: VTO_EXACT means a longer key exists, not
 * that its translation may be shown. Uses the existing BINARY primary key. */
int vto_has_prefix(VtoIndex *,const char *,size_t);
/* Exact first, then normalization, optional bounded normalized Levenshtein.
 * fuzzy=0 off, 1 legacy default, or percentage 50..100. Old normalized
 * indexes need no rebuild; a new length index accelerates candidate reads. */
int vto_lookup_match(VtoIndex *,const char *,size_t,char *,size_t,size_t *,int fuzzy);
/* Optional worker-owned cancellation, consulted only for fuzzy fallback. */
int vto_lookup_match_cancel(VtoIndex *,const char *,size_t,char *,size_t,size_t *,int fuzzy,VtoCancel,void *);
void vto_close(VtoIndex *);
/* A strict flat UTF-8 JSON object (source -> translation) is the initial
 * supported format. The original is read only. Call finish only on success. */
int vto_import_json(VtoIndex *,const char *source);
/* Explicitly mapped, ordinary SQLite table. No guessing or arbitrary SQL.
 * The source must be a standalone rollback-journal database, not live WAL. */
int vto_import_sqlite(VtoIndex *,const char *source,const char *table,const char *key,const char *text);
/* Observed LunaTranslator/Flamecho export: artificialtrans(source,
 * machineTrans), where machineTrans is {"rengong":"..."}. */
int vto_import_luna(VtoIndex *,const char *source);
#endif
