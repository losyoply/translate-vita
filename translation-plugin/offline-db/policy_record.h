/* Per-title fixed policy; no arbitrary paths or contents in broker requests. */
#ifndef VTO_POLICY_RECORD_H
#define VTO_POLICY_RECORD_H
#include "selection_record.h"
#include "fuzzy_policy.h"
typedef struct {uint32_t gen;unsigned mode,fuzzy;int valid;} VtoPolicy;
static inline uint32_t vto_policy_hash(const unsigned char *b){uint32_t h=2166136261u;for(unsigned i=0;i<12;i++)h=(h^b[i])*16777619u;return h;}
static inline VtoPolicy vto_policy_parse(const unsigned char *b,size_t n){VtoPolicy p={0};if(n!=16||memcmp(b,"VTP2",4)||vto_get32(b+12)!=vto_policy_hash(b)||b[8]>3||!vto_fuzzy_setting_valid(b[9])||b[10]||b[11])return p;p.gen=vto_get32(b+4);p.mode=b[8];p.fuzzy=b[9];p.valid=p.gen!=0;return p;}
static inline VtoPolicy vto_policy_latest(VtoPolicy a,VtoPolicy b){return a.valid&&(!b.valid||a.gen>=b.gen)?a:b;}
static inline int vto_policy_encode(unsigned char b[16],uint32_t gen,unsigned mode,unsigned fuzzy){if(!gen||mode>3||!vto_fuzzy_setting_valid(fuzzy))return 0;memset(b,0,16);memcpy(b,"VTP2",4);vto_set32(b+4,gen);b[8]=(unsigned char)mode;b[9]=(unsigned char)fuzzy;vto_set32(b+12,vto_policy_hash(b));return 1;}
#endif
