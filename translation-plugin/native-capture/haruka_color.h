/* PCSG01157 01.01: observed CP932 inline glossary markers 6B 01 / 6B 00.
 * Only enable for the verified direct R4 site. No speculative pointer walks. */
#ifndef VT_HARUKA_COLOR_H
#define VT_HARUKA_COLOR_H
#include <stdint.h>
#include <string.h>
static inline int vthc_identity(const char *title,unsigned version,uint32_t nid,uint32_t off){
    return title&&!strcmp(title,"PCSG01157")&&version==0x0101u&&nid==0xC19A3E88u&&off==0x5C980u;
}
static inline int vthc_lead(uint8_t b){return (b>=0x81u&&b<=0x9fu)||(b>=0xe0u&&b<=0xfcu);}
static inline int vthc_trail(uint8_t b){return (b>=0x40u&&b<=0x7eu)||(b>=0x80u&&b<=0xfcu);}
/* Detect only at character boundaries, never inside a CP932 glyph. */
static inline int vthc_has_open(const uint8_t *p,unsigned n){
    for(unsigned i=0;i<n;){
        if(p[i]==0x6bu&&i+1u<n&&p[i+1u]==1u)return 1;
        i+=vthc_lead(p[i])&&i+1u<n&&vthc_trail(p[i+1u])?2u:1u;
    }
    return 0;
}
/* Bounded, in-place parse of a fresh readable span. Require paired markers,
 * an actual final NUL, valid CP932 boundaries and nonempty color segments.
 * Reject unknown control bytes rather than accidentally joining records. */
static inline unsigned vthc_parse(uint8_t *p,unsigned n){
    unsigned i=0,w=0,opened=0,closed=0,start=0;
    while(i<n){
        uint8_t b=p[i++];
        if(!b)return !opened&&closed&&w?w:0;
        if(b==0x6bu&&i<n&&p[i]==1u){
            if(opened)return 0;
            opened=1;start=w;i++;continue;
        }
        if(b==0x6bu&&i<n&&!p[i]&&opened){
            if(w==start)return 0;
            opened=0;closed++;i++;continue;
        }
        if(vthc_lead(b)){
            if(i>=n||!vthc_trail(p[i]))return 0;
            p[w++]=b;p[w++]=p[i++];continue;
        }
        if(b<0x20u&&b!='\n'&&b!='\r'&&b!='\t')return 0;
        if(b==0x7fu||b==0x80u||b==0xa0u||b>=0xfdu)return 0;
        p[w++]=b;
    }
    return 0;
}
#endif
