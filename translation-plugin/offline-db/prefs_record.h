/* Fixed little-endian record, independent of host structure layout. */
#ifndef VT_PREFS_RECORD_H
#define VT_PREFS_RECORD_H
#include "selection_record.h"
#include "fuzzy_policy.h"
#include "../native-capture/prefs.h"
#define VTP_FIELDS 18u
#define VTP_BYTES (12u+4u*VTP_FIELDS)
typedef struct {uint32_t gen,fields[VTP_FIELDS];int valid;} VtpRecord;
/* VTL3 keeps its size and opacity=100 in the low byte. High byte is a
 * generation-scoped fuzzy override: 0 unset, 1 off, 50..100 percent.
 * Existing records have no override and still validate byte-for-byte. */
static inline unsigned vtp_fuzzy_override(unsigned value){return 100u|((value?vto_fuzzy_threshold(value):1u)<<8);}
static inline unsigned vtp_effective_fuzzy(const uint32_t *a,uint32_t policy_gen,unsigned fallback){unsigned v=a[11]>>8;return a[17]==policy_gen&&v?(v==1?0:v):fallback;}
static inline int vtp_valid(const uint32_t *a){VtcLayout l={a[0],a[1],a[2],a[3],a[4],a[5]};VtcPrefs p={a[6],a[7],a[8],a[9],a[10],a[11]&255u,a[12],a[13],a[14]};return layout_valid(l)&&prefs_valid(p)&&(a[11]&255u)==100&&vto_fuzzy_setting_valid(a[11]>>8)&&a[15]<=1&&(!a[15]||l.w)&&a[16]<=3;}
static inline uint32_t vtp_hash(const unsigned char *b){uint32_t h=2166136261u;for(unsigned i=0;i<VTP_BYTES-4;i++)h=(h^b[i])*16777619u;return h;}
static inline VtpRecord vtp_parse(const unsigned char *b,size_t n){VtpRecord p={0};if(!b||n!=VTP_BYTES||memcmp(b,"VTL3",4)||vto_get32(b+VTP_BYTES-4)!=vtp_hash(b))return p;p.gen=vto_get32(b+4);for(unsigned i=0;i<VTP_FIELDS;i++)p.fields[i]=vto_get32(b+8+4*i);p.valid=p.gen&&vtp_valid(p.fields);return p;}
static inline int vtp_encode(unsigned char *b,uint32_t gen,const uint32_t *a){if(!gen||!vtp_valid(a))return 0;memcpy(b,"VTL3",4);vto_set32(b+4,gen);for(unsigned i=0;i<VTP_FIELDS;i++)vto_set32(b+8+4*i,a[i]);vto_set32(b+VTP_BYTES-4,vtp_hash(b));return 1;}
static inline VtpRecord vtp_latest(VtpRecord a,VtpRecord b){return a.valid&&(!b.valid||a.gen>=b.gen)?a:b;}
#endif
