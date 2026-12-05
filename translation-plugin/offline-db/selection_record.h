/* GPL-3.0. Manager and game agree on the two-slot, path-free selection ABI. */
#ifndef VTO_SELECTION_RECORD_H
#define VTO_SELECTION_RECORD_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct {uint32_t gen;char id[18];int valid;} VtoSelection;
static inline int vto_pack_id(const char *s){if(!s||strlen(s)!=17||s[0]!='p')return 0;for(unsigned i=1;i<17;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return 0;return 1;}
static inline uint32_t vto_get32(const unsigned char *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static inline void vto_set32(unsigned char *p,uint32_t x){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(x>>(8*i));}
static inline uint32_t vto_selection_checksum(const unsigned char *p){uint32_t h=2166136261u;for(unsigned i=0;i<28;i++)h=(h^p[i])*16777619u;return h;}
static inline VtoSelection vto_selection_parse(const unsigned char *b,size_t n){VtoSelection s={0};if(!b||n!=32||memcmp(b,"VTS1",4)||vto_get32(b+28)!=vto_selection_checksum(b)||b[25]||b[26]||b[27])return s;memcpy(s.id,b+8,17);s.gen=vto_get32(b+4);s.valid=s.gen&&vto_pack_id(s.id);return s;}
static inline VtoSelection vto_selection_latest(VtoSelection a,VtoSelection b){return a.valid&&(!b.valid||a.gen>=b.gen)?a:b;}
static inline int vto_selection_encode(unsigned char b[32],uint32_t gen,const char *id){if(!b||!gen||!vto_pack_id(id))return 0;memset(b,0,32);memcpy(b,"VTS1",4);vto_set32(b+4,gen);memcpy(b+8,id,17);vto_set32(b+28,vto_selection_checksum(b));return 1;}
#endif
