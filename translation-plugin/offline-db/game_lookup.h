/* GPL-3.0. Read-only, single-worker game lookup experiment. No filesystem
 * operations or SQLite calls are allowed in a hook/display callback. */
#ifndef VTO_GAME_LOOKUP_H
#define VTO_GAME_LOOKUP_H
#include "service_worker.h"
#include "selection_record.h"
#define VTO_GAME_HEAP_BYTES (1024u*1024u)
enum { VTO_GAME_IDLE, VTO_GAME_NO_SELECTION, VTO_GAME_OPEN_DENIED, VTO_GAME_ENGINE, VTO_GAME_READY, VTO_GAME_LOW_MEMORY, VTO_GAME_DB_ERROR };
typedef struct {
    VtoWorker worker;VtoSession session;VtoRequest request;VtoReply reply;
    unsigned state,queries;int detail,slot_a,slot_b;uint32_t generation;
    char pack[18];int heap_id;void *heap;
} VtoGameLookup;
int vto_game_open(VtoGameLookup *,const char *root,const char *title,uint32_t epoch);
int vto_game_line(VtoGameLookup *,const char *,size_t);
void vto_game_close(VtoGameLookup *);
#endif
