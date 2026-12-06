/* GPL-3.0. Fixed-width, path-free, read-only local translation broker ABI. */
#ifndef VTO_BROKER_PROTOCOL_H
#define VTO_BROKER_PROTOCOL_H
#include <stdint.h>
#define VTB_ABI 1u
#define VTB_PAGE 4096u
#define VTB_MAX_DB (512u*1024u*1024u)
#define VTB_TITLE "PCSG01157"
#define VTB_ROOT "ux0:data/VitaTranslateOffline/index/" VTB_TITLE
enum { VTB_OPEN=1, VTB_READ, VTB_CLOSE };
enum { VTB_INVALID=-100, VTB_DENIED=-101, VTB_BUSY=-102, VTB_TIMEOUT=-103, VTB_NO_SELECTION=-104, VTB_STALE=-105, VTB_IO=-106, VTB_FORMAT=-107, VTB_NOT_LINKED=-108 };
typedef struct {uint32_t abi,op,ticket,offset,length;} VtbRequest;
typedef struct {uint32_t abi,ticket,size,generation,length;int32_t status,detail,slot_a,slot_b;char pack[20];unsigned char data[VTB_PAGE];} VtbReply;
typedef char VtbReqSize[(sizeof(VtbRequest)==20)?1:-1];
typedef char VtbReplySize[(sizeof(VtbReply)==4152)?1:-1];
int vtoBrokerCall(const VtbRequest *,VtbReply *);
#endif
