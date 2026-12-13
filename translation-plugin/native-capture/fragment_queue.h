/* Bounded ordered raw captures. No allocation, I/O or waiting in callback.
 * Any missed event invalidates the chain; never join across a known gap. */
#ifndef VT_FRAGMENT_QUEUE_H
#define VT_FRAGMENT_QUEUE_H
#include <stdint.h>
#include <string.h>
#define VTF_QUEUE 32u
#define VTF_RAW 512u
typedef struct {uint64_t us;unsigned n,enc,epoch;uint8_t raw[VTF_RAW];} VtfEvent;
typedef struct {unsigned lock,epoch,read_epoch,head,count;VtfEvent rows[VTF_QUEUE];} VtfQueue;
/* A discontinuity belongs between events, not to the entire queue. Tag
 * subsequent captures with a new epoch even if the consumer is busy. */
static inline void vtf_gap(VtfQueue *q){__atomic_add_fetch(&q->epoch,1u,__ATOMIC_ACQ_REL);}
static inline void vtf_offer(VtfQueue *q,uint64_t us,const uint8_t *p,unsigned n,unsigned enc){
    if(!p||!n||n>VTF_RAW||__atomic_exchange_n(&q->lock,1u,__ATOMIC_ACQUIRE)){vtf_gap(q);return;}
    /* Actual overflow is different from an empty callback: discard the
     * saturated backlog, mark a boundary, and retain the newest capture. */
    if(q->count==VTF_QUEUE){q->head=q->count=0;vtf_gap(q);}
    VtfEvent *r=&q->rows[(q->head+q->count)%VTF_QUEUE];
    r->epoch=__atomic_load_n(&q->epoch,__ATOMIC_ACQUIRE);
    r->us=us;r->n=n;r->enc=enc;memcpy(r->raw,p,n);q->count++;
    __atomic_store_n(&q->lock,0u,__ATOMIC_RELEASE);
}
/* -1 gap, 0 empty/busy, 1 event. Consumer resets assembly on a gap. */
static inline int vtf_take(VtfQueue *q,VtfEvent *r){
    if(__atomic_exchange_n(&q->lock,1u,__ATOMIC_ACQUIRE))return 0;
    int rc=0;
    unsigned epoch=q->count?q->rows[q->head].epoch:__atomic_load_n(&q->epoch,__ATOMIC_ACQUIRE);
    /* Emit the boundary before consuming the next event, leaving that
     * event queued. A trailing gap also resets an incomplete assembly. */
    if(epoch!=q->read_epoch){q->read_epoch=epoch;rc=-1;}
    else if(q->count){*r=q->rows[q->head];q->head=(q->head+1u)%VTF_QUEUE;q->count--;rc=1;}
    __atomic_store_n(&q->lock,0u,__ATOMIC_RELEASE);return rc;
}
#endif
