/* PCSG00708 01.01 only. TalkWindow.render IL calls SpriteText.set_Text
 * twice (name, message) or once (center/rose message), or not at all.
 * A frame is committed at the next render entry, never from unrelated
 * SpriteText callers or the first (name) call of a normal frame.
 * All functions are pure, bounded and called under the capture lock. */
#ifndef VT_MONO_DIALOGUE_00708_H
#define VT_MONO_DIALOGUE_00708_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define VMD_UNITS 512u
#define VMD_CAP 1537u
typedef struct {
    uint32_t begin,end,owner;
    unsigned active,calls,frames,accepted,duplicate,invalid,seq,seen;
    size_t candidate_n,latest_n;
    char candidate[VMD_CAP],latest[VMD_CAP];
} VmdCapture;
static inline unsigned vmd_u16(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
/* Game setMessage handles $, @ and # as inline color controls. Do not
 * remove other punctuation, normalize kana, or truncate long strings. */
static inline size_t vmd_decode(const uint8_t *raw,unsigned units,char *out,size_t cap){
    if(!raw||!out||!cap||!units||units>VMD_UNITS)return 0;
    size_t n=0;unsigned jp=0;
    for(unsigned i=0;i<units;i++){
        uint32_t c=vmd_u16(raw+2*i);
        if(c=='$'||c=='@'||c=='#')continue;
        if(c>=0xd800u&&c<=0xdbffu){if(i+1>=units)return 0;unsigned lo=vmd_u16(raw+2*++i);if(lo<0xdc00u||lo>0xdfffu)return 0;c=0x10000u+((c-0xd800u)<<10)+(lo-0xdc00u);}
        else if(c>=0xdc00u&&c<=0xdfffu)return 0;
        if(!c||c==0xffffu||c==0xfffeu||(c<32u&&c!=9u&&c!=10u&&c!=13u)||c==127u)return 0;
        if(c=='\r'){if(i+1<units&&vmd_u16(raw+2*(i+1))=='\n')i++;c='\n';}
        jp+=(c>=0x3000u&&c<=0x30ffu)||(c>=0x3400u&&c<=0x9fffu)||(c>=0xff61u&&c<=0xff9fu)||(c>=0x20000u&&c<=0x2ffffu);
        unsigned k=c<0x80u?1u:c<0x800u?2u:c<0x10000u?3u:4u;
        if(k>=cap-n)return 0;
        if(k==1)out[n++]=(char)c;
        else {out[n++]=(char)((k==2?0xc0u:k==3?0xe0u:0xf0u)|(c>>(6*(k-1))));for(unsigned j=k-1;j>0;j--)out[n++]=(char)(0x80u|((c>>(6*(j-1)))&63u));}
    }
    if(!jp||!n)return 0;
    out[n]=0;return n;
}
static inline int vmd_caller(const VmdCapture *s,uint32_t lr,uint32_t owner){
    lr&=~1u;return s->active&&owner==s->owner&&lr>s->begin&&lr<s->end;
}
static inline void vmd_render(VmdCapture *s,uint32_t owner){
    if(s->active){
        if(s->calls&&s->calls<=2u&&s->candidate_n&&s->owner==owner){
            if(s->latest_n==s->candidate_n&&!memcmp(s->latest,s->candidate,s->candidate_n))s->duplicate++;
            else {memcpy(s->latest,s->candidate,s->candidate_n+1);s->latest_n=s->candidate_n;s->accepted++;if(++s->seq==0)++s->seq;}
        }else if(s->calls)s->invalid++;
    }
    s->active=1;s->owner=owner;s->calls=0;s->candidate_n=0;s->frames++;
}
/* Count even empty/invalid name arguments, so the second call is still
 * recognized as the message. A third call violates the observed IL. */
static inline void vmd_sprite(VmdCapture *s,const uint8_t *raw,unsigned units){
    if(s->calls>=3u)return;
    s->calls++;s->candidate_n=s->calls<=2u?vmd_decode(raw,units,s->candidate,sizeof(s->candidate)):0;
}
static inline size_t vmd_poll(VmdCapture *s,char *out,size_t cap){
    if(!out||!s->latest_n||s->seq==s->seen||s->latest_n>=cap)return 0;
    memcpy(out,s->latest,s->latest_n+1);s->seen=s->seq;return s->latest_n;
}
#endif
