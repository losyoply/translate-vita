#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "broker_core.h"
#include "prefs_record.h"
#include "prefs_write.h"
static unsigned char files[4][VTP_BYTES];static unsigned sizes[4],exists[4];static int torn,read_error,open_error,write_count;
static int index_for(const char *p){const char *titles[]={"PCSG01157","PCSG00992"};char expected[128];for(int i=0;i<2;i++)for(int j=0;j<2;j++){snprintf(expected,sizeof(expected),"%s%s/prefs.%c",VTB_ROOT_PREFIX,titles[i],'a'+j);if(!strcmp(expected,p))return i*2+j;}return -1;}
static int op(const char *p){int i=index_for(p);if(open_error&&i==0)return -13;return i>=0&&exists[i]?i:-2;}
static int rd(int fd,void *p,unsigned n,uint32_t off){assert(fd>=0&&fd<4&&off==0);if(read_error&&fd==0)return -5;if(n>sizes[fd])n=sizes[fd];memcpy(p,files[fd],n);return (int)n;}
static int sz(int fd,uint32_t *n){*n=sizes[fd];return 0;}
static int cl(int fd){assert(fd>=0&&fd<4);return 0;}
static int wr(const char *p,const unsigned char *b,unsigned n){int i=index_for(p);assert(i>=0&&n==VTP_BYTES);write_count++;if(torn)n=7;memcpy(files[i],b,n);sizes[i]=n;exists[i]=1;return torn?-1:0;}
static const VtbIo io={op,rd,sz,cl};
static VtbReply r;
static int run(VtbPrefsRequest *q,const char *t,unsigned opn){q->header.op=opn;vtb_run_prefs(&io,wr,t,q,&r);return r.status;}
static int step,got_bytes,sync_rc,sync_status,close_rc;
static int mock_write(int fd,const void *data,unsigned n){assert(fd==42&&data&&n==VTP_BYTES&&step==0);step=1;return got_bytes;}
static int mock_sync(int fd,int *status){assert(fd==42&&status&&step==1&&got_bytes==VTP_BYTES);step=2;*status=sync_status;return sync_rc;}
static int mock_close(int fd){assert(fd==42&&(step==1||step==2));step=3;return close_rc;}
static void test_write_sequence(void){unsigned char b[VTP_BYTES]={0};
    got_bytes=VTP_BYTES;step=0;assert(!vtb_finish_prefs_write(42,b,sizeof(b),mock_write,mock_sync,mock_close)&&step==3);
    got_bytes=0;step=0;assert(vtb_finish_prefs_write(42,b,sizeof(b),mock_write,mock_sync,mock_close)==VTB_IO&&step==3);
    got_bytes=-5;step=0;assert(vtb_finish_prefs_write(42,b,sizeof(b),mock_write,mock_sync,mock_close)==VTB_IO&&step==3);
    got_bytes=VTP_BYTES-1;step=0;assert(vtb_finish_prefs_write(42,b,sizeof(b),mock_write,mock_sync,mock_close)==VTB_IO&&step==3);
    got_bytes=VTP_BYTES;sync_rc=-1;step=0;assert(vtb_finish_prefs_write(42,b,sizeof(b),mock_write,mock_sync,mock_close)==VTB_IO&&step==3);
    sync_rc=0;sync_status=-1;step=0;assert(vtb_finish_prefs_write(42,b,sizeof(b),mock_write,mock_sync,mock_close)==VTB_IO&&step==3);
    sync_status=0;close_rc=-1;step=0;assert(vtb_finish_prefs_write(42,b,sizeof(b),mock_write,mock_sync,mock_close)==VTB_IO&&step==3);
}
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
    /* Interrupted first creation: existing empty file is not an unreadable
     * file, and is safe to initialize again on the next explicit save. */
    memset(sizes,0,sizeof(sizes));memset(exists,0,sizeof(exists));exists[0]=1;
    assert(run(&q,"PCSG01157",VTB_PREFS_GET)==VTB_NO_SELECTION);
    int before=write_count;read_error=1;assert(run(&q,"PCSG01157",VTB_PREFS_SET)==VTB_IO&&write_count==before);read_error=0;
    open_error=1;assert(run(&q,"PCSG01157",VTB_PREFS_SET)==VTB_IO&&write_count==before);open_error=0;
    assert(run(&q,"PCSG01157",VTB_PREFS_SET)==0&&sizes[0]==VTP_BYTES&&write_count==before+1);
    assert(run(&q,"PCSG01157",VTB_PREFS_GET)==0&&vtp_parse(r.data,r.length).valid);
    assert(vtp_effective_fuzzy(q.fields,7,85)==85); /* legacy record */
    q.fields[11]=vtp_fuzzy_override(75);assert(run(&q,"PCSG01157",VTB_PREFS_SET)==0);
    assert(run(&q,"PCSG01157",VTB_PREFS_GET)==0);v=vtp_parse(r.data,r.length);
    assert(v.valid&&vtp_effective_fuzzy(v.fields,7,85)==75&&vtp_effective_fuzzy(v.fields,8,90)==90);
    q.fields[11]=vtp_fuzzy_override(0);assert(run(&q,"PCSG01157",VTB_PREFS_SET)==0);
    assert(run(&q,"PCSG01157",VTB_PREFS_GET)==0);v=vtp_parse(r.data,r.length);assert(v.valid&&vtp_effective_fuzzy(v.fields,7,85)==0);
    q.fields[11]=100u|(49u<<8);assert(run(&q,"PCSG01157",VTB_PREFS_SET)==VTB_INVALID);
    test_write_sequence();
    puts("offline prefs: first creation, empty recovery, guarded sync, I/O failure, roundtrip, torn write, title isolation and validation PASS");return 0;}
