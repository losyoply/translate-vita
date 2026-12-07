/* GPL-3.0. Fixed-width, path-free, read-only local translation broker ABI. */
#ifndef VTO_BROKER_PROTOCOL_H
#define VTO_BROKER_PROTOCOL_H
#include <stdint.h>
#define VTB_ABI 1u
#define VTB_PAGE 4096u
#define VTB_MAX_DB (512u*1024u*1024u)
#define VTB_TITLE "PCSG01157"
#define VTB_ROOT_PREFIX "ux0:data/VitaTranslateOffline/index/"
#define VTB_ROOT VTB_ROOT_PREFIX VTB_TITLE
#define VTB_PROFILE_PATH "ux0:data/VitaTranslateOffline/hooks/profiles.vjhp"
#define VTB_HOOK_ROOT "ux0:data/VitaTranslateOffline/hooks/"
enum { VTB_OPEN=1, VTB_READ, VTB_CLOSE, VTB_PROFILE, VTB_CUSTOM_PROFILE, VTB_SC3, VTB_SFO, VTB_POLICY, VTB_PREFS_GET, VTB_PREFS_SET, VTB_PROBE };
#define VTB_RELEASE_STATUS 12u
#define VTB_RELEASE_DIGEST_BYTES 64u
enum {VTB_SFO_UX_APP,VTB_SFO_UX_PATCH,VTB_SFO_UR_APP,VTB_SFO_GRO_APP};
enum { VTB_INVALID=-100, VTB_DENIED=-101, VTB_BUSY=-102, VTB_TIMEOUT=-103, VTB_NO_SELECTION=-104, VTB_STALE=-105, VTB_IO=-106, VTB_FORMAT=-107, VTB_NOT_LINKED=-108 };
typedef struct {uint32_t abi,op,ticket,offset,length;} VtbRequest;
/* SET alone has a fixed 18-word extension; no paths, pointers or variable sizes. */
typedef struct {VtbRequest header;uint32_t fields[18];} VtbPrefsRequest;
typedef struct {uint32_t abi,ticket,size,generation,length;int32_t status,detail,slot_a,slot_b;char pack[20];unsigned char data[VTB_PAGE];} VtbReply;
typedef char VtbReqSize[(sizeof(VtbRequest)==20)?1:-1];
typedef char VtbReplySize[(sizeof(VtbReply)==4152)?1:-1];
int vtoBrokerCall(const VtbRequest *,VtbReply *);
#endif
