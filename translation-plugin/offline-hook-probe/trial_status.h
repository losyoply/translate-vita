/* GPL-3.0. Bounded ASCII diagnostic view; no font engine or file/network I/O.
 * Hex preview allows the tester to recover CP932 bytes even if the in-game
 * filesystem is inaccessible. It is intentionally not a production subtitle. */
#ifndef VTC_TRIAL_STATUS_H
#define VTC_TRIAL_STATUS_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define VTC_TRIAL_PREVIEW 96u
#define VTC_TRIAL_ROWS 10u
#define VTC_TRIAL_COLS 64u
typedef struct { char line[VTC_TRIAL_ROWS][VTC_TRIAL_COLS]; } VtcTrialView;
enum { VTC_TRIAL_START, VTC_TRIAL_VERSION, VTC_TRIAL_MODULE, VTC_TRIAL_RANGE,
       VTC_TRIAL_PLACEMENT, VTC_TRIAL_PIN_REQUIRED, VTC_TRIAL_PIN_MISMATCH,
       VTC_TRIAL_READY, VTC_TRIAL_HOOK_FAILED, VTC_TRIAL_HOOKED, VTC_TRIAL_LOW_MEMORY };
static inline const char *vtc_trial_stage(unsigned s) {
    switch(s) {
    case VTC_TRIAL_START:return "INITIALIZING";
    case VTC_TRIAL_VERSION:return "REFUSED: GAME VERSION";
    case VTC_TRIAL_MODULE:return "REFUSED: MAIN MODULE";
    case VTC_TRIAL_RANGE:return "REFUSED: CODE MAPPING";
    case VTC_TRIAL_PLACEMENT:return "REFUSED: UNSAFE INSTRUCTION";
    case VTC_TRIAL_PIN_REQUIRED:return "READ-ONLY: SIGNATURE NOT PINNED";
    case VTC_TRIAL_PIN_MISMATCH:return "REFUSED: SIGNATURE MISMATCH";
    case VTC_TRIAL_READY:return "VALIDATED: WAITING FOR DISPLAY";
    case VTC_TRIAL_HOOK_FAILED:return "REFUSED: TAIHEN HOOK ERROR";
    case VTC_TRIAL_HOOKED:return "HOOK ACTIVE - ADVANCE DIALOGUE";
    case VTC_TRIAL_LOW_MEMORY:return "REFUSED: LOW MEMORY";
    default:return "REFUSED: UNKNOWN";
    }
}
static inline void vtc_trial_put(char *line, size_t *pos, const char *s) {
    while (*s && *pos+1 < VTC_TRIAL_COLS) line[(*pos)++] = *s++;
    line[*pos] = 0;
}
static inline void vtc_trial_hex(char *line, size_t *pos, uint32_t v, unsigned digits) {
    static const char hex[]="0123456789ABCDEF";
    if (digits>8) digits=8;
    while(digits && *pos+1 < VTC_TRIAL_COLS) line[(*pos)++]=hex[(v>>(4*--digits))&15u];
    line[*pos]=0;
}
static inline void vtc_trial_view(VtcTrialView *v, unsigned stage, uint32_t nid,
                                  uint32_t offset, const uint8_t sig[16], int rc,
                                  uint32_t hits, uint32_t seq, const uint8_t *raw, unsigned n) {
    memset(v,0,sizeof(*v)); size_t p=0;
    vtc_trial_put(v->line[0],&p,"VITA TRANSLATE / OFFLINE HOOK TRIAL");
    p=0; vtc_trial_put(v->line[1],&p,vtc_trial_stage(stage));
    p=0; vtc_trial_put(v->line[2],&p,"NID "); vtc_trial_hex(v->line[2],&p,nid,8);
    vtc_trial_put(v->line[2],&p,"  OFFSET ");vtc_trial_hex(v->line[2],&p,offset,8);
    vtc_trial_put(v->line[2],&p,"  RC ");vtc_trial_hex(v->line[2],&p,(uint32_t)rc,8);
    p=0;vtc_trial_put(v->line[3],&p,"SIG ");
    for(unsigned i=0;i<16&&sig;i++)vtc_trial_hex(v->line[3],&p,sig[i],2);
    p=0;vtc_trial_put(v->line[4],&p,"HITS ");vtc_trial_hex(v->line[4],&p,hits,8);
    vtc_trial_put(v->line[4],&p," SEQ ");vtc_trial_hex(v->line[4],&p,seq,8);
    vtc_trial_put(v->line[4],&p," BYTES ");vtc_trial_hex(v->line[4],&p,n,4);
    for(unsigned row=0;row<4;row++){
        p=0;unsigned start=row*24u;
        for(unsigned i=start;raw&&i<n&&i<start+24u;i++)vtc_trial_hex(v->line[row+5],&p,raw[i],2);
    }
    p=0;vtc_trial_put(v->line[9],&p,n>VTC_TRIAL_PREVIEW?"CP932 PREFIX ONLY / NO OCR / OFFLINE":"CP932 HEX / NO OCR / OFFLINE");
}
static inline void vtc_trial_version(VtcTrialView *v,const char *version) {
    /* The longest status plus the usual five-character APP_VER fits. */
    size_t p=strlen(v->line[1]);vtc_trial_put(v->line[1],&p,"  VER ");
    if(!version||!*version)vtc_trial_put(v->line[1],&p,"?");
    else for(unsigned i=0;i<5&&version[i]&&p+1<VTC_TRIAL_COLS;i++){
        unsigned c=(unsigned char)version[i];v->line[1][p++]=c>=32&&c<=126?(char)c:'?';
        v->line[1][p]=0;
    }
}

/* A known runtime build pin is separate from the upstream placement check.
 * An unpinned build must NOT patch code, even when its prologue is plausible. */
typedef struct { uint32_t nid, offset; uint8_t sig[16]; } VtcTrialPin;
/* Explicit little-endian on-disk record; no native struct padding. The
 * optional pin is supplied by the developer only after inspecting the
 * observed build. An absent/malformed pin can never authorize a patch. */
#define VTC_TRIAL_PIN_BYTES 32u
static inline int vtc_trial_pin_parse(VtcTrialPin *p,const uint8_t *b,size_t n) {
    if(!p)return 0;
    memset(p,0,sizeof(*p));
    if(!b||n!=VTC_TRIAL_PIN_BYTES||memcmp(b,"VTCPIN01",8))return 0;
    uint32_t nid=0,off=0;unsigned nonzero=0;
    for(unsigned i=0;i<4;i++){nid|=(uint32_t)b[8+i]<<(8*i);off|=(uint32_t)b[12+i]<<(8*i);}
    for(unsigned i=0;i<16;i++)nonzero|=b[16+i];
    if(!nid||off!=0x5c980u||!nonzero)return 0;
    p->nid=nid;p->offset=off;memcpy(p->sig,b+16,16);return 1;
}
static inline unsigned vtc_trial_pin_gate(const VtcTrialPin *pin, uint32_t nid, uint32_t off, const uint8_t sig[16]) {
    if (!pin || !pin->nid || !sig) return VTC_TRIAL_PIN_REQUIRED;
    return pin->nid==nid && pin->offset==off && !memcmp(pin->sig,sig,16)
        ? VTC_TRIAL_READY:VTC_TRIAL_PIN_MISMATCH;
}
#endif
