/* Experimental worker-owned CALL consensus. Retain bounded raw events,
 * never wait or query SQLite in the game's copy callbacks. No title offsets. */
#ifndef VT_CALL_EVENT_TRIAL_H
#define VT_CALL_EVENT_TRIAL_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define VE_QUEUE 64u
#define VE_RAW 512u
#define VE_TEXT 1537u
#define VE_KEYS 64u
#define VE_PENDING 12u
#define VE_MAX_AGE 700u
#define VE_PAIR_MS 250u
#define VE_PROOF 3u
#define VE_PROOF_SOURCES 24u
#define VE_SINGLE_SETTLE 250u
#define VE_PAIR_HOLD 1500u
#define VE_WEAK_MAX 8u
/* Rollout gate, not an address rule. Only the physically tested build uses
 * event consensus; all other games retain their existing Hook engine. */
static inline int ve_verified_build(const char *title,uint16_t version,uint32_t nid){
    return title&&((!strcmp(title,"PCSG00866")&&version==0x0102u&&nid==0x2f76aa3cu)||
                  (!strcmp(title,"PCSG00530")&&version==0x0100u&&nid==0x846f514cu));
}
typedef struct {uint32_t caller,ms,n,weak,seq;uint8_t raw[VE_RAW];} VeEvent;
typedef struct {uint32_t caller,hash,n,ms;} VeKey;
typedef struct {uint32_t lock,head,count,drops,weak_count;VeKey last[VE_KEYS];VeEvent events[VE_QUEUE];} VeQueue;
typedef struct {uint32_t caller,ms,n;char text[VE_TEXT];} VePending;
typedef struct {unsigned next;VePending pending[VE_PENDING];} VeConsensus;
typedef struct {uint32_t caller,last_ms,proof[VE_PROOF],last_proof_ms;unsigned count;VePending candidate;} VeSource;
typedef struct {VeSource sources[VE_PROOF_SOURCES];uint32_t pair_ms;unsigned has_pair;} VeSingle;
static inline int ve_lock(uint32_t *lock){return !__atomic_exchange_n(lock,1u,__ATOMIC_ACQUIRE);}
static inline void ve_unlock(uint32_t *lock){__atomic_store_n(lock,0u,__ATOMIC_RELEASE);}
static inline int ve_offer_ex(VeQueue *q,uint32_t caller,uint32_t ms,const uint8_t *p,unsigned n,unsigned weak,uint32_t seq){
    if(!caller||!p||!n||n>VE_RAW||(!weak&&n<4)|| (weak&&n>64u))return 0;
    uint32_t h=2166136261u;unsigned high=0;
    for(unsigned i=0;i<n;i++){h=(h^p[i])*16777619u;high+=(p[i]>=0x80u);}
    if(!weak&&high<2)return 0;
    if(!ve_lock(&q->lock)){__atomic_add_fetch(&q->drops,1u,__ATOMIC_RELAXED);return 0;}
    VeKey *k=&q->last[(caller^(caller>>8))%VE_KEYS];
    /* Suppress a hot copy of the same bytes, not a later dialogue revisit. */
    if(k->caller==caller&&k->hash==h&&k->n==n&&(uint32_t)(ms-k->ms)<VE_PAIR_MS){ve_unlock(&q->lock);return 0;}
    /* Weak events never evict an ordinary event or monopolize the queue. */
    if(weak&&(q->weak_count>=VE_WEAK_MAX||q->count==VE_QUEUE)){__atomic_add_fetch(&q->drops,1u,__ATOMIC_RELAXED);ve_unlock(&q->lock);return 0;}
    *k=(VeKey){caller,h,n,ms};
    if(q->count==VE_QUEUE){if(q->events[q->head].weak)q->weak_count--;q->head=(q->head+1u)%VE_QUEUE;q->count--;__atomic_add_fetch(&q->drops,1u,__ATOMIC_RELAXED);}
    VeEvent *e=&q->events[(q->head+q->count)%VE_QUEUE];e->caller=caller;e->ms=ms;e->n=n;e->weak=weak;e->seq=seq;memcpy(e->raw,p,n);q->count++;if(weak)q->weak_count++;
    ve_unlock(&q->lock);return 1;
}
static inline int ve_offer(VeQueue *q,uint32_t caller,uint32_t ms,const uint8_t *p,unsigned n){return ve_offer_ex(q,caller,ms,p,n,0,0);}
static inline int ve_take(VeQueue *q,VeEvent *e){
    if(!ve_lock(&q->lock))return 0;
    if(!q->count){ve_unlock(&q->lock);return 0;}
    *e=q->events[q->head];if(e->weak)q->weak_count--;q->head=(q->head+1u)%VE_QUEUE;q->count--;ve_unlock(&q->lock);return 1;
}
static inline int ve_short_fresh(const VeEvent *e,uint32_t selected,uint32_t seen,uint32_t now){
    return e->weak&&e->seq&&selected&&e->caller==selected&&
        (!seen||(int32_t)(e->seq-seen)>0)&&(uint32_t)(now-e->ms)<=VE_MAX_AGE;
}
/* Only after exact DB resolution. Compare actual bytes, not hash equality.
 * Distinct caller agreement is evidence, not an OCR proof of visibility. */
static inline int ve_consensus(VeConsensus *s,uint32_t caller,uint32_t ms,const char *text,unsigned n){
    if(!caller||!n||n>=VE_TEXT)return 0;
    int agreed=0;VePending *same=0;
    for(unsigned i=0;i<VE_PENDING;i++){
        VePending *p=&s->pending[i];
        if(!p->caller||p->n!=n||(uint32_t)(ms-p->ms)>VE_PAIR_MS||memcmp(p->text,text,n))continue;
        if(p->caller!=caller)agreed=1;else same=p;
    }
    VePending *p=same?same:&s->pending[s->next++%VE_PENDING];
    p->caller=caller;p->ms=ms;p->n=n;memcpy(p->text,text,n);
    return agreed;
}
/* Learn a single-source fallback from distinct exact hits observed across
 * time, rather than counting a rapid preload burst as three proofs. */
static inline int ve_single_observe_ex(VeSingle *s,uint32_t caller,uint32_t ms,const char *text,unsigned n,int proof){
    if(!caller||!n||n>=VE_TEXT)return 0;
    VeSource *p=0,*old=&s->sources[0];
    for(unsigned i=0;i<VE_PROOF_SOURCES;i++){
        VeSource *a=&s->sources[i];
        if(a->caller==caller){p=a;break;}
        if(!a->caller||(old->caller&&(uint32_t)(ms-a->last_ms)>(uint32_t)(ms-old->last_ms)))old=a;
    }
    if(!proof&&(!p||p->count<VE_PROOF))return 0;
    if(!p){p=old;memset(p,0,sizeof(*p));p->caller=caller;}
    uint32_t h=2166136261u;for(unsigned i=0;i<n;i++)h=(h^(uint8_t)text[i])*16777619u;if(!h)h=1;
    int distinct=1;for(unsigned i=0;i<p->count;i++)if(p->proof[i]==h)distinct=0;
    if(proof&&distinct&&p->count<VE_PROOF&&(!p->count||(uint32_t)(ms-p->last_proof_ms)>=VE_SINGLE_SETTLE)){
        p->proof[p->count++]=h;p->last_proof_ms=ms;
    }
    p->last_ms=ms;
    /* Repeated rendering of the same line must not restart its settle timer. */
    if(p->candidate.n==n&&!memcmp(p->candidate.text,text,n)&&(uint32_t)(ms-p->candidate.ms)<=VE_MAX_AGE)return 1;
    p->candidate.caller=caller;p->candidate.ms=ms;p->candidate.n=n;memcpy(p->candidate.text,text,n);
    return 1;
}
static inline void ve_single_observe(VeSingle *s,uint32_t caller,uint32_t ms,const char *text,unsigned n){(void)ve_single_observe_ex(s,caller,ms,text,n,1);}
static inline void ve_single_pair(VeSingle *s,uint32_t ms){
    s->pair_ms=ms;s->has_pair=1;
    /* A confirmed pair wins the current batch, not a leftover single. */
    for(unsigned i=0;i<VE_PROOF_SOURCES;i++)s->sources[i].candidate.n=0;
}
static inline size_t ve_single_pick(VeSingle *s,uint32_t now,char *out,size_t cap){
    if(s->has_pair&&(uint32_t)(now-s->pair_ms)<VE_PAIR_HOLD)return 0;
    VeSource *best=0;
    for(unsigned i=0;i<VE_PROOF_SOURCES;i++){
        VeSource *p=&s->sources[i];VePending *c=&p->candidate;
        if(!c->n)continue;
        if((uint32_t)(now-c->ms)>VE_MAX_AGE){c->n=0;continue;}
        if(p->count<VE_PROOF)continue;
        if((uint32_t)(now-c->ms)<VE_SINGLE_SETTLE)return 0;
        if(best&&(best->candidate.n!=c->n||memcmp(best->candidate.text,c->text,c->n)))return 0;
        if(!best||(int32_t)(c->ms-best->candidate.ms)>0)best=p;
    }
    if(!best||best->candidate.n>=cap)return 0;
    size_t n=best->candidate.n;memcpy(out,best->candidate.text,n);out[n]=0;
    for(unsigned i=0;i<VE_PROOF_SOURCES;i++)s->sources[i].candidate.n=0;
    return n;
}
#endif
