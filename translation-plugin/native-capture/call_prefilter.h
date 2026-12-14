/* CALL-only prefix-aware admission. Keep the original raw buffer unchanged
 * for the pinned title filter and exact database match on the worker. */
#ifndef VT_CALL_PREFILTER_H
#define VT_CALL_PREFILTER_H
#include "call_filter_match.h"
#include "hook_place.h"

static inline int vt_call_ifengine(const VtCallFilters *f){
    if(!f||f->overflow)return 0;
    for(unsigned i=0;i<f->count;i++)switch(f->items[i].filter){
        case VJO_RF_IFENGINE: case VJO_RF_PCSG00448: case VJO_RF_PCSG00469:
        case VJO_RF_PCSG00853: case VJO_RF_PCSG00472: case VJO_RF_PCSG00766:
            return 1;
        default: break;
    }
    return 0;
}

/* Only observed, non-text presentation commands. Do not skip #Ruby or
 * #Name (they can carry real text). Limit work to a short prefix and require
 * numeric arguments and a closing bracket. Never scan arbitrary markup. */
static inline unsigned vt_call_if_prefix(const uint8_t *p,unsigned n){
    unsigned off=0;
    for(unsigned tag=0;tag<4u&&off<64u&&off<n;tag++){
        unsigned left=n-off,head=0;
        if(left>=7u&&!memcmp(p+off,"#Scale[",7u))head=7u;
        else break;
        unsigned i=off+head,digits=0,dots=0,frac=0;
        while(i<n&&i<64u){
            unsigned b=p[i];
            if(b>='0'&&b<='9'){digits++;if(dots)frac++;}
            else if(b=='.'&&digits&&!dots)dots=1;
            else break;
            i++;
        }
        if(!digits||(dots&&!frac)||i>=n||i>=64u||p[i]!=']')break;
        off=i+1u;
    }
    return off;
}

static inline int vt_call_prefilter(const VtCallFilters *f,const uint8_t *p,unsigned n){
    if(vjo_place_text_prefilter(p,n))return 1;
    if(!p||!vt_call_ifengine(f))return 0;
    unsigned off=vt_call_if_prefix(p,n);
    return off&&off<n&&vjo_place_text_prefilter(p+off,n-off);
}

/* A small extra admission lane, NOT a general binary-to-text guess. Scan
 * complete short strings; allow one Japanese lexical character and common
 * dialogue punctuation, or punctuation alone. The worker must still find
 * an unambiguous exact/layout key, and punctuation cannot teach a caller. */
enum {VT_SHORT_NONE,VT_SHORT_WORD,VT_SHORT_DIALOGUE,VT_SHORT_PUNCT};
static inline int vt_short_ascii(unsigned c){
    return c=='!'||c=='?'||c=='.'||c==','||c=='-'||c=='~'||c=='\''||c=='"';
}
static inline int vt_short_punct(unsigned c){
    return vt_short_ascii(c)||c==0x2014u||c==0x2015u||c==0x2025u||c==0x2026u||
        c==0x3001u||c==0x3002u||(c>=0x3008u&&c<=0x3011u)||c==0x30fbu||
        c==0xff01u||c==0xff1fu||c==0xff0cu||c==0xff0eu||c==0xff5eu||c==0x301cu;
}
static inline int vt_short_word(unsigned c){
    return (c>=0x3041u&&c<=0x3096u)||(c>=0x30a1u&&c<=0x30fau)||
        (c>=0x3400u&&c<=0x4dbfu)||(c>=0x4e00u&&c<=0x9fffu);
}
static inline unsigned vt_short_class(unsigned words,unsigned punct){
    return words==1u?(punct>=2u?VT_SHORT_DIALOGUE:VT_SHORT_WORD):(!words&&punct?VT_SHORT_PUNCT:VT_SHORT_NONE);
}
static inline unsigned vt_short_utf8(const uint8_t *p,unsigned n){
    unsigned words=0,punct=0;
    if(!p||!n||n>64u)return 0;
    for(unsigned i=0;i<n;){
        unsigned c=p[i++];
        if(c>=0xe0u&&c<=0xefu){
            if(n-i<2u||(p[i]&0xc0u)!=0x80u||(p[i+1]&0xc0u)!=0x80u||
               (c==0xe0u&&p[i]<0xa0u)||(c==0xedu&&p[i]>=0xa0u))return 0;
            c=((c&15u)<<12)|((p[i]&63u)<<6)|(p[i+1]&63u);i+=2u;
        }else if(c>=0x80u)return 0;
        if(vt_short_word(c))words++;
        else if(vt_short_punct(c))punct++;
        else return 0;
        if(words>1u||words+punct>16u)return 0;
    }
    return vt_short_class(words,punct);
}
static inline unsigned vt_short_cp932(const uint8_t *p,unsigned n){
    unsigned words=0,punct=0;
    if(!p||!n||n>64u)return 0;
    for(unsigned i=0;i<n;){
        unsigned a=p[i++];
        if(a<0x80u){if(!vt_short_ascii(a))return 0;punct++;}
        else{
            if(i>=n)return 0;
            unsigned b=p[i++];if(b<0x40u||b==0x7fu||b>0xfcu)return 0;
            if((a==0x82u&&b>=0x9fu&&b<=0xf1u)||(a==0x83u&&b<=0x96u)||
               (a>=0x88u&&a<=0x9fu)||(a>=0xe0u&&a<=0xeau))words++;
            else if(a==0x81u&&(b==0x41u||b==0x42u||b==0x43u||b==0x44u||b==0x45u||
                    b==0x48u||b==0x49u||b==0x5cu||b==0x60u||b==0x63u||b==0x64u||
                    (b>=0x71u&&b<=0x7au)))punct++;
            else return 0;
        }
        if(words>1u||words+punct>16u)return 0;
    }
    return vt_short_class(words,punct);
}
static inline unsigned vt_call_short_kind(const VtCallFilters *f,const uint8_t *p,unsigned n){
    if(!p||!n||n>64u)return 0;
    if(vt_call_ifengine(f)){
        unsigned off=vt_call_if_prefix(p,n);p+=off;n-=off;
    }
    if(n>=2u&&p[n-2u]=='#'&&p[n-1u]=='n')n-=2u;
    unsigned k=vt_short_utf8(p,n);return k?k:vt_short_cp932(p,n);
}
/* The hot path uses cheap lead/trail checks. On the worker, check every
 * CP932 cell against Rubi's actual mapping: its ordinary decoder can drop
 * unmapped cells. Do not let that lossy behavior create a weak exact hit. */
static inline unsigned vt_call_short_verified(const VtCallFilters *f,const uint8_t *p,unsigned n){
    unsigned k=vt_call_short_kind(f,p,n);if(!k)return 0;
    if(vt_call_ifengine(f)){unsigned off=vt_call_if_prefix(p,n);p+=off;n-=off;}
    if(n>=2u&&p[n-2u]=='#'&&p[n-1u]=='n')n-=2u;
    if(vt_short_utf8(p,n))return k;
    unsigned words=0,punct=0;
    for(unsigned i=0;i<n;){
        unsigned step=p[i]<0x80u?1u:2u;char cell[8];
        if(step>n-i)return 0;
        size_t len=vjo_hook_decode(VJO_HOOK_ENC_CP932,p+i,step,cell,sizeof(cell),0);
        unsigned c=vt_short_utf8((const uint8_t*)cell,(unsigned)len);
        if(c==VT_SHORT_WORD)words++;
        else if(c==VT_SHORT_PUNCT)punct++;
        else return 0;
        i+=step;
    }
    return vt_short_class(words,punct)==k?k:0;
}
/* Resolved UTF-8 keys may have become punctuation-only after a title filter.
 * Such keys never earn a discovery proof, even outside the short lane. */
static inline int vt_call_punct_key(const char *s,size_t n){
    unsigned punct=0;
    for(size_t i=0;i<n;){
        unsigned c=(uint8_t)s[i++];
        if(c>=0xe0u&&c<=0xefu&&n-i>=2u&&((uint8_t)s[i]&0xc0u)==0x80u&&((uint8_t)s[i+1]&0xc0u)==0x80u){
            c=((c&15u)<<12)|(((uint8_t)s[i]&63u)<<6)|((uint8_t)s[i+1]&63u);i+=2u;
        }else if(c>=0x80u)return 0;
        if(vt_short_punct(c))punct++;
        else if(c!=' '&&c!='\t'&&c!='\r'&&c!='\n'&&c!=0x3000u)return 0;
    }
    return punct!=0;
}
#endif
