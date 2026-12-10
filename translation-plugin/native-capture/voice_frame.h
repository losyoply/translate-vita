/* GPL-3.0. Bounded LIBP voice record parser. Only the verified build and
 * memcpy caller may use this path. No allocation, pointer following or DB. */
#ifndef VT_VOICE_FRAME_H
#define VT_VOICE_FRAME_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define VTV_FRAME_MAX 512u
#define VTV_CALLER 0x1125fbu
static inline int vtv_identity(const char *title,uint16_t ver,uint32_t nid){
    return title&&!strcmp(title,"PCSG00753")&&ver==0x0100u&&nid==0x5A3A4551u;
}
static inline unsigned vtv_frame(const uint8_t *p,size_t n,unsigned *off,unsigned *len){
    if(!p||!off||!len||n<19u||n>VTV_FRAME_MAX)return 0;
    unsigned end=(unsigned)n;
    if(p[end-1u]!=0||p[end-2u]!=6u||p[end-3u]!=7u)return 0;
    end-=3u;
    if(end>=2u&&p[end-2u]==7u&&p[end-1u]==9u)end-=2u;
    for(unsigned i=0;i<=64u&&i+12u<end;i++){
        if(!p[i])return 0;
        if(p[i]!=7u||p[i+1u]!=8u||p[i+2u]!='v'||p[i+3u]!='_'||p[i+4u]<'a'||p[i+4u]>'z'||p[i+5u]<'a'||p[i+5u]>'z'||p[i+11u])continue;
        unsigned j=6u;while(j<11u&&p[i+j]>='0'&&p[i+j]<='9')j++;
        if(j!=11u)continue;
        unsigned b=i+12u;if(end-b<4u)return 0;
        for(j=b;j<end;j++)if(!p[j]||p[j]==7u)return 0;
        *off=b;*len=end-b;return 1;
    }
    return 0;
}
#endif
