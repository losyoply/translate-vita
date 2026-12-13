/* Worker-only prefix assembly. A bounded byte buffer, not a fragment count.
 * Never reveal a DB continuation before the game actually emits it. */
#ifndef VT_FRAGMENT_ASSEMBLY_H
#define VT_FRAGMENT_ASSEMBLY_H
#include "../offline-db/index.h"
#include <string.h>
#define VTF_IDLE_US UINT64_C(10000000)
typedef int (*VtfCheck)(void *,const char *,size_t);
typedef struct {char key[VTO_KEY_MAX+1],last[VTO_KEY_MAX+1],candidate[VTO_KEY_MAX+1];size_t n,last_n;uint64_t us;} VtfAssembly;
enum {VTF_UNCHANGED=0,VTF_READY=1,VTF_HOLD=2};
static inline void vtf_clear(VtfAssembly *s){s->n=s->last_n=0;s->us=0;}
static inline int vtf_expired(VtfAssembly *s,uint64_t us){return s->n&&(us<s->us||us-s->us>=VTF_IDLE_US);}
static inline int vtf_hold(VtfAssembly *s,const char *p,size_t n,const char *last,size_t ln,uint64_t us){
    memmove(s->key,p,n);s->key[n]=0;s->n=n;memcpy(s->last,last,ln);s->last_n=ln;s->us=us;return VTF_HOLD;
}
/* out contains the latest observed fragment on entry, and the full key on
 * READY. Independent exact/ambiguous results win over a speculative join. */
static inline int vtf_assemble(VtfAssembly *s,char out[VTO_KEY_MAX+1],size_t *n,uint64_t us,VtfCheck exact,VtfCheck prefix,void *ctx){
    size_t k=*n;
    if(!k||k>VTO_KEY_MAX||!vto_utf8(out,k)){vtf_clear(s);return VTF_UNCHANGED;}
    if(vtf_expired(s,us))vtf_clear(s);
    int e=exact(ctx,out,k);
    if(e!=VTO_MISS){vtf_clear(s);return VTF_READY;}
    if(s->n){
        /* Repeated delivery of the same fragment must not grow the key. */
        if((s->last_n==k&&!memcmp(s->last,out,k))||(s->n==k&&!memcmp(s->key,out,k)))return VTF_UNCHANGED;
        size_t cn=0;
        if(k>s->n&&!memcmp(out,s->key,s->n)){memcpy(s->candidate,out,k);cn=k;}
        else if(k<=VTO_KEY_MAX-s->n){memcpy(s->candidate,s->key,s->n);memcpy(s->candidate+s->n,out,k);cn=s->n+k;}
        if(cn){
            s->candidate[cn]=0;
            int joined=exact(ctx,s->candidate,cn);
            if(joined==VTO_EXACT){memcpy(out,s->candidate,cn+1);*n=cn;vtf_clear(s);return VTF_READY;}
            if(joined==VTO_MISS&&prefix(ctx,s->candidate,cn)==VTO_EXACT)return vtf_hold(s,s->candidate,cn,out,k,us);
        }
        vtf_clear(s);
    }
    if(prefix(ctx,out,k)==VTO_EXACT)return vtf_hold(s,out,k,out,k,us);
    return VTF_READY;
}
#endif
