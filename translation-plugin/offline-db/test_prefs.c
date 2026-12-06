#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "broker_core.h"
#include "prefs_record.h"
static unsigned char files[4][VTP_BYTES];static unsigned sizes[4];static int torn;
static int index_for(const char *p){const char *titles[]={"PCSG01157","PCSG00992"};char expected[128];for(int i=0;i<2;i++)for(int j=0;j<2;j++){snprintf(expected,sizeof(expected),"%s%s/prefs.%c",VTB_ROOT_PREFIX,titles[i],'a'+j);if(!strcmp(expected,p))return i*2+j;}return -1;}
static int op(const char *p){int i=index_for(p);return i>=0&&sizes[i]?i:-2;}
static int rd(int fd,void *p,unsigned n,uint32_t off){assert(fd>=0&&fd<4&&off==0);if(n>sizes[fd])n=sizes[fd];memcpy(p,files[fd],n);return (int)n;}
static int sz(int fd,uint32_t *n){*n=sizes[fd];return 0;}
static int cl(int fd){assert(fd>=0&&fd<4);return 0;}
static int wr(const char *p,const unsigned char *b,unsigned n){int i=index_for(p);assert(i>=0&&n==VTP_BYTES);if(torn)n=7;memcpy(files[i],b,n);sizes[i]=n;return torn?-1:0;}
static const VtbIo io={op,rd,sz,cl};
static VtbReply r;
static int run(VtbPrefsRequest *q,const char *t,unsigned opn){q->header.op=opn;vtb_run_prefs(&io,wr,t,q,&r);return r.status;}
int main(void){VtbPrefsRequest q={{VTB_ABI,VTB_PREFS_GET,0,0,0},{880,16,10,20,800,160,48,380,864,144,26,100,0,1,1,0,2,7}};
    assert(run(&q,"PCSG01157",VTB_PREFS_GET)==VTB_NO_SELECTION);
    assert(run(&q,"PCSG01157",VTB_PREFS_SET)==0);assert(run(&q,"PCSG01157",VTB_PREFS_GET)==0);VtpRecord v=vtp_parse(r.data,r.length);assert(v.valid&&v.gen==1&&v.fields[15]==0&&v.fields[16]==2&&v.fields[17]==7);
    assert(run(&q,"PCSG01157",VTB_PREFS_SET)==0&&!sizes[1]);
    q.fields[10]=32;q.fields[12]=1;q.fields[15]=1;assert(run(&q,"PCSG01157",VTB_PREFS_SET)==0);assert(run(&q,"PCSG01157",VTB_PREFS_GET)==0);v=vtp_parse(r.data,r.length);assert(v.valid&&v.gen==2&&v.fields[10]==32&&v.fields[12]==1&&v.fields[15]==1);
    q.fields[10]=34;torn=1;assert(run(&q,"PCSG01157",VTB_PREFS_SET)==VTB_IO);torn=0;assert(run(&q,"PCSG01157",VTB_PREFS_GET)==0);v=vtp_parse(r.data,r.length);assert(v.gen==2&&v.fields[10]==32);
    assert(run(&q,"PCSG00992",VTB_PREFS_GET)==VTB_NO_SELECTION);
    assert(run(&q,"PCSG00992",VTB_PREFS_SET)==0);assert(run(&q,"PCSG00992",VTB_PREFS_GET)==0);v=vtp_parse(r.data,r.length);assert(v.gen==1&&v.fields[10]==34);
    q.fields[11]=50;assert(run(&q,"PCSG00992",VTB_PREFS_SET)==VTB_INVALID);q.fields[11]=100;q.fields[8]=999;assert(run(&q,"PCSG00992",VTB_PREFS_SET)==VTB_INVALID);q.fields[8]=864;
    assert(run(&q,"../evil!!",VTB_PREFS_SET)==VTB_INVALID);q.header.offset=1;assert(run(&q,"PCSG00992",VTB_PREFS_SET)==VTB_INVALID);q.header.offset=0;
    files[2][0]^=1;assert(run(&q,"PCSG00992",VTB_PREFS_GET)==VTB_FORMAT);assert(run(&q,"PCSG00992",VTB_PREFS_SET)==VTB_FORMAT);
    puts("offline prefs: roundtrip, torn write, title isolation and validation PASS");return 0;}
