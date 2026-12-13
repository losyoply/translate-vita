/* Bounded ordered raw captures. No allocation, I/O or waiting in callback.
 * Any missed event invalidates the chain; never join across a known gap. */
#ifndef VT_FRAGMENT_QUEUE_H
#define VT_FRAGMENT_QUEUE_H
#include <stdint.h>
#include <string.h>
#define VTF_QUEUE 32u
#define VTF_RAW 512u
typedef struct {uint64_t us;unsigned n,enc;uint8_t raw[VTF_RAW];} VtfEvent;
typedef struct {unsigned lock,gap,head,count;VtfEvent rows[VTF_QUEUE];} VtfQueue;
static inline void vtf_gap(VtfQueue *q){__atomic_store_n(&q->gap,1u,__ATOMIC_RELEASE);}
static inline void vtf_offer(VtfQueue *q,uint64_t us,const uint8_t *p,unsigned n,unsigned enc){
    if(!p||!n||n>VTF_RAW||__atomic_exchange_n(&q->lock,1u,__ATOMIC_ACQUIRE)){vtf_gap(q);return;}
    if(q->count==VTF_QUEUE)vtf_gap(q);
    else {VtfEvent *r=&q->rows[(q->head+q->count)%VTF_QUEUE];r->us=us;r->n=n;r->enc=enc;memcpy(r->raw,p,n);q->count++;}
    __atomic_store_n(&q->lock,0u,__ATOMIC_RELEASE);
}
/* -1 gap, 0 empty/busy, 1 event. Consumer resets assembly on a gap. */
static inline int vtf_take(VtfQueue *q,VtfEvent *r){
    if(__atomic_exchange_n(&q->lock,1u,__ATOMIC_ACQUIRE))return 0;
    int rc=0;
    if(__atomic_exchange_n(&q->gap,0u,__ATOMIC_ACQ_REL)){q->head=q->count=0;rc=-1;}
    else if(q->count){*r=q->rows[q->head];q->head=(q->head+1u)%VTF_QUEUE;q->count--;rc=1;}
    __atomic_store_n(&q->lock,0u,__ATOMIC_RELEASE);return rc;
}
#endif
