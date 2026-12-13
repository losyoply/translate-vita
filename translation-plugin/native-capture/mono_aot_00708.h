/* PCSG00708 01.01. Legacy Mono static AOT symbol tables:
 * [hash, name, address, name, address, ..., 0, 0]. Resolve only the exact
 * managed assembly MVID, never arbitrary pointers outside module segments. */
#ifndef VT_MONO_AOT_00708_H
#define VT_MONO_AOT_00708_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct {uint32_t base,n;const uint8_t *p;} VmaRegion;
#define VMA_HASH_KEYS 65535u
#define VMA_HASH_CHAIN 128u
typedef struct {uint32_t methods,end,offsets,info,version,table;unsigned matches,matched_build;uint32_t off[3];unsigned hash_fields,hash_distance,hash_valid;} VmaResult;
static inline const uint8_t *vma_ptr(const VmaRegion r[2],uint32_t a,unsigned n){
    for(unsigned i=0;i<2;i++)if(r[i].p&&a>=r[i].base&&a-r[i].base<=r[i].n&&n<=r[i].n-(a-r[i].base))return r[i].p+(a-r[i].base);
    return 0;
}
static inline uint32_t vma_word(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline int vma_str(const VmaRegion r[2],uint32_t a,const char *s){
    unsigned n=(unsigned)strlen(s)+1;const uint8_t *p=vma_ptr(r,a,n);return p&&!memcmp(p,s,n);
}
static inline unsigned vma_guid(const VmaRegion r[2],uint32_t a){
    static const char g[2][37]={"2B5581A3-150C-4312-B778-4F35DEB51C85","7A79AE13-44BA-4BB5-91F8-DAFF0FC5082C"};
    const uint8_t *p=vma_ptr(r,a,37);if(!p)return 0;
    for(unsigned k=0;k<2;k++){
        unsigned i=0;for(;i<37;i++){unsigned c=p[i];if(c>='a'&&c<='f')c-=32;if(c!=(unsigned char)g[k][i])break;}
        if(i==37)return 100+k;
    }
    return 0;
}
/* Legacy Mono static globals begin with a pointer to a chained uint16 hash
 * table, then name/value pairs.  Do not infer the start by ASCII adjacency:
 * the real Vita table can contain intervening unfamiliar/non-ASCII names.
 * The runtime's hash lookup is the authoritative mapping.  Bound every
 * chain, index and read, and require the exact assembly identity. */
static inline unsigned vma_half(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static inline uint32_t vma_hash(const char *s){uint32_t h=0;while(*s)h=h*31u+(unsigned char)*s++;return h;}
static inline int vma_lookup(const VmaRegion r[2],uint32_t start,const char *name,uint32_t *value,uint32_t *slot){
    const uint8_t *p=vma_ptr(r,start,4);if(!p)return 0;
    uint32_t h=vma_word(p);p=vma_ptr(r,h,2);if(!p)return 0;
    unsigned size=vma_half(p);if(!size||h>UINT32_MAX-2u||!vma_ptr(r,h+2u,4u*size))return 0;
    unsigned bucket=vma_hash(name)%size;
    for(unsigned k=0;k<VMA_HASH_CHAIN;k++){
        if(bucket>65535u||h>UINT32_MAX-2u-4u*bucket)return 0;
        p=vma_ptr(r,h+2u+4u*bucket,4);if(!p)return 0;
        unsigned ix=vma_half(p),next=vma_half(p+2);
        if(!ix||ix>VMA_HASH_KEYS||start>UINT32_MAX-8u*ix)return 0;
        uint32_t a=start+4u+8u*(ix-1u);p=vma_ptr(r,a,8);if(!p)return 0;
        if(vma_str(r,vma_word(p),name)){*value=vma_word(p+4);if(slot)*slot=a;return 1;}
        if(!next||next==bucket)return 0;
        bucket=next;
    }
    return 0;
}
static inline void vma_scan(const VmaRegion r[2],VmaResult *out){
    memset(out,0,sizeof(*out));
    static const char *const names[]={"mono_aot_assembly_name","mono_assembly_guid","mono_aot_version","methods","methods_end","code_offsets","mono_aot_file_info"};
    static const unsigned rid[3]={5269,2201,5257};
    for(unsigned seg=0;seg<2;seg++){
        if(!r[seg].p||r[seg].n<8)continue;
        for(unsigned i=0;i<=r[seg].n-8;i+=4){
            const uint8_t *p=r[seg].p+i;uint32_t key=vma_word(p),val=vma_word(p+4);
            if(!vma_str(r,key,names[0])||(!vma_str(r,val,"Assembly-CSharp")&&!vma_str(r,val,"Assembly-CSharp.dll")))continue;
            uint32_t anchor=r[seg].base+i;
            for(unsigned back=0;back<VMA_HASH_KEYS&&i>=4u+8u*back;back++){
                uint32_t start=anchor-4u-8u*back,slots=0,v[7]={0};
                if(!vma_lookup(r,start,names[0],&v[0],&slots)||slots!=anchor||v[0]!=val)continue;
                unsigned mask=1u;
                for(unsigned k=1;k<7;k++)if(vma_lookup(r,start,names[k],&v[k],0)||(k==5&&vma_lookup(r,start,"method_offsets",&v[k],0)))mask|=1u<<k;
                unsigned guid=vma_guid(r,v[1]);
                if(mask!=127u||guid!=101||!vma_str(r,v[2],"67"))continue;
                uint32_t methods=v[3]&~1u,end=v[4]&~1u;
                if(methods>=end||methods<r[0].base||end-r[0].base>r[0].n||!vma_ptr(r,methods,end-methods)||!vma_ptr(r,v[6],4))continue;
                const uint8_t *idx=vma_ptr(r,v[5],6261u*4u);if(!idx)continue;
                unsigned valid=0;
                for(unsigned k=0;k<6261;k++){uint32_t d=vma_word(idx+4*k);if(d==UINT32_MAX)continue;if(d>=end-methods||(d&1u)){valid=0;break;}valid++;}
                if(valid<3000)continue;
                out->matches++;out->table=start;out->methods=methods;out->end=end;out->offsets=v[5];out->version=67;out->info=v[6];out->matched_build=guid;
                out->hash_fields=mask;out->hash_distance=back;out->hash_valid=valid;
                for(unsigned k=0;k<3;k++){
                    uint32_t d=vma_word(idx+4*(rid[k]-1u));
                    if(d!=UINT32_MAX&&d<end-methods&&end-methods-d>=20u&&!(d&3u))out->off[k]=methods-r[0].base+d;
                }
            }
        }
    }
    if(out->matches!=1)memset(out->off,0,sizeof(out->off));
}
/* The closest following compiled method defines the maximum caller range.
 * Only use the same validated code-offset table, never a guessed span. */
static inline uint32_t vma_method_end(const VmaRegion r[2],const VmaResult *a,uint32_t off){
    if(a->matches!=1||a->version!=67||!off||a->methods<r[0].base||a->end<=a->methods)return 0;
    uint32_t first=a->methods-r[0].base,end=a->end-r[0].base;
    if(off<first||off>=end||end>r[0].n)return 0;
    const uint8_t *idx=vma_ptr(r,a->offsets,6261u*4u);if(!idx)return 0;
    for(unsigned k=0;k<6261u;k++){
        uint32_t d=vma_word(idx+4u*k);if(d==UINT32_MAX||d>=a->end-a->methods)continue;
        uint32_t p=first+d;if(p>off&&p<end)end=p;
    }
    return end>off&&end-off<=0x4000u?end:0;
}
#endif
