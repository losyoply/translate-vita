/* GPL-3.0. PCSG00491 experimental fixed-record CALL decoder.
 * No game pointers are followed, and no allocation or DB in the callback. */
#ifndef VT_STRIDE_RECORD_H
#define VT_STRIDE_RECORD_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define VTSR_BYTES 260u
#define VTSR_WORDS 130u
#define VTSR_START 9u
#define VTSR_CALLER 0x1247fu
static inline int vtsr_identity(const char *title,uint16_t appv,uint32_t nid){
    return title&&!strcmp(title,"PCSG00491")&&appv==0x0101u&&nid==0x207BF219u;
}
enum {VTSR_OK=1,VTSR_BAD_SIZE=2,VTSR_UNKNOWN=3,VTSR_NO_END=4,VTSR_OVERFLOW=5,VTSR_EMPTY=6};
static inline unsigned vtsr_parse(const uint16_t *w,unsigned words,
                                  const uint16_t *map,unsigned mapsz,
                                  char *out,unsigned cap,unsigned *used){
    unsigned n=0,color=0,kana=0;*used=0;
    if(!cap)return VTSR_OVERFLOW;
    out[0]=0;
    if(words!=VTSR_WORDS)return VTSR_BAD_SIZE;
    for(unsigned i=VTSR_START;i<words;i++){
        unsigned id=w[i],c;
        *used=i+1;
        if(id==0xfffbu){
            if(color)goto unknown;
            while(n&&out[n-1]=='\n')n--;
            out[n]=0;
            if(!n||!kana){out[0]=0;return VTSR_EMPTY;}
            return VTSR_OK;
        }
        if(id==0xff4du){
            if(color||i+1u>=words||w[i+1u]>=0xff00u)goto unknown;
            color=1;i++;continue;
        }
        if(id==0xff4cu){if(!color)goto unknown;color=0;continue;}
        if(id==0xfffeu)c='\n';
        else if(id<mapsz&&map[id])c=map[id];
        else goto unknown;
        if(c>=0x3041u&&c<=0x30fau)kana++;
        unsigned bytes=c<0x80u?1u:c<0x800u?2u:3u;
        if(bytes>=cap-n){out[0]=0;return VTSR_OVERFLOW;}
        if(bytes==1)out[n++]=(char)c;
        else if(bytes==2){out[n++]=(char)(0xc0u|(c>>6));out[n++]=(char)(0x80u|(c&63u));}
        else{out[n++]=(char)(0xe0u|(c>>12));out[n++]=(char)(0x80u|((c>>6)&63u));out[n++]=(char)(0x80u|(c&63u));}
    }
    out[0]=0;return VTSR_NO_END;
unknown:
    out[0]=0;return VTSR_UNKNOWN;
}
/* One latest record. Nonblocking callback/worker exchange, no backlog.
 * A new wrong-sized record invalidates previous pending data. */
typedef struct {unsigned lock,seq,valid;uint16_t words[VTSR_WORDS];} VtsrLatest;
static inline void vtsr_offer(VtsrLatest *s,const void *data,size_t n){
    if(__atomic_exchange_n(&s->lock,1u,__ATOMIC_ACQUIRE))return;
    s->valid=data&&n==VTSR_BYTES;
    if(s->valid){
        const volatile uint8_t *p=data;
        for(unsigned i=0;i<VTSR_WORDS;i++)s->words[i]=(uint16_t)(p[2u*i]|((uint16_t)p[2u*i+1u]<<8));
    }
    if(++s->seq==0)++s->seq;
    __atomic_store_n(&s->lock,0u,__ATOMIC_RELEASE);
}
/* 0=no new record, 1=new record, -1=new rejected record. */
static inline int vtsr_take(VtsrLatest *s,unsigned *seen,uint16_t out[VTSR_WORDS]){
    if(__atomic_exchange_n(&s->lock,1u,__ATOMIC_ACQUIRE))return 0;
    int r=0;
    if(s->seq&&s->seq!=*seen){
        *seen=s->seq;r=s->valid?1:-1;
        if(r==1)memcpy(out,s->words,sizeof(s->words));
    }
    __atomic_store_n(&s->lock,0u,__ATOMIC_RELEASE);return r;
}
#endif
