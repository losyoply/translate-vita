/* GPL-3.0. Shared strict UTF-8 validation; no database dependency. */
#include "text_limits.h"
int vto_utf8(const char *s,size_t n){
    if(!s||!n)return 0;
    for(size_t i=0;i<n;){
        unsigned a=(unsigned char)s[i++],m=0,cp=0,min=0;
        if(!a)return 0;
        if(a<0x80)continue;
        if(a>=0xc2&&a<=0xdf){m=1;cp=a&31;min=0x80;}
        else if(a>=0xe0&&a<=0xef){m=2;cp=a&15;min=0x800;}
        else if(a>=0xf0&&a<=0xf4){m=3;cp=a&7;min=0x10000;}
        else return 0;
        if(m>n-i)return 0;
        while(m--){unsigned b=(unsigned char)s[i++];if((b&0xc0)!=0x80)return 0;cp=(cp<<6)|(b&63);}
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return 0;
    }return 1;
}
