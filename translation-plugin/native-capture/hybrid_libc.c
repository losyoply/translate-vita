/* Additional freestanding string routines required by the pinned Rubi
 * observer. main.c already owns the five memory/string primitives. */
#include <psp2/kernel/clib.h>
#include <stddef.h>
void *memchr(const void *s,int c,size_t n){return sceClibMemchr(s,c,n);}
int strcmp(const char *a,const char *b){return sceClibStrcmp(a,b);}
int strncmp(const char *a,const char *b,size_t n){return sceClibStrncmp(a,b,n);}
char *strchr(const char *s,int c){return sceClibStrchr(s,c);}
char *strstr(const char *a,const char *b){return sceClibStrstr(a,b);}
int abs(int n){return n<0?-n:n;}
