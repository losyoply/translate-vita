/* GPL-3.0. Transport-independent offline lookup protocol. No sockets,
 * filesystem paths or arbitrary SQL cross the game/service boundary.
 * The future Vita transport must authenticate callers, copy user buffers
 * safely and serialize broker operations. Never call from a hook callback. */
#ifndef VTO_SERVICE_H
#define VTO_SERVICE_H
#include <stdint.h>
#include <stddef.h>
#define VTO_SERVICE_ABI 1u
#define VTO_SERVICE_KEY 1536u
#define VTO_SERVICE_TEXT 8192u
typedef enum { VTO_REPLY_UNAVAILABLE=-1,VTO_REPLY_INVALID=-2,VTO_REPLY_LIMIT=-3,
               VTO_REPLY_MISSING=0,VTO_REPLY_EXACT=1,VTO_REPLY_AMBIGUOUS=2 } VtoReplyCode;
typedef struct {
    uint32_t abi,epoch,sequence,length;
    char key[VTO_SERVICE_KEY];
} VtoRequest;
typedef struct {
    uint32_t abi,epoch,sequence;
    int32_t status;
    uint32_t length;
    char text[VTO_SERVICE_TEXT];
} VtoReply;
/* Fixed width ABI, checked at compile time on host and ARM. */
typedef char VtoRequestSize[(sizeof(VtoRequest)==16+VTO_SERVICE_KEY)?1:-1];
typedef char VtoReplySize[(sizeof(VtoReply)==20+VTO_SERVICE_TEXT)?1:-1];
typedef struct {
    uint32_t epoch,sequence;
    unsigned enabled,paused,pending,awaiting,available;
    VtoRequest current;
    VtoReply shown;
} VtoSession;
/* Single-owner session; epoch is allocated by the trusted session owner,
 * must be nonzero and not reused while any old request could survive. */
int vto_session_begin(VtoSession *,uint32_t epoch);
void vto_session_end(VtoSession *);
void vto_session_pause(VtoSession *,int paused);
/* New dialogue invalidates old reply immediately; same key does not create
 * another automatic request. Paused dialogue is kept, not queried. */
int vto_session_dialogue(VtoSession *,const char *,size_t);
int vto_session_manual(VtoSession *);
int vto_session_take(VtoSession *,VtoRequest *);
int vto_session_accept(VtoSession *,const VtoReply *);
int vto_request_valid(const VtoRequest *);
int vto_reply_valid(const VtoReply *);
#endif
