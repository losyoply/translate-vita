#include <assert.h>
#include <stdio.h>
#include "broker_core.h"
#include "selection_record.h"
#include "policy_record.h"
#include "../native-capture/hybrid_startup.h"
typedef struct {const char *path;const unsigned char *data;unsigned size;} File;
static unsigned char archive[128*1024],sel_a[32],sel_b[32],db_a[4096],db_b[4096],custom[1024],sfo[]={1,2,3},policy[16];static unsigned nb,nc,opens,closes;
static File files[8];
static int op(const char *path){for(unsigned i=0;i<8;i++)if(files[i].path&&!strcmp(path,files[i].path)){opens++;return (int)i;}return -2;}
static int rd(int fd,void *out,unsigned n,uint32_t off){assert(fd>=0&&fd<8);File *f=&files[fd];if(off>f->size)return -1;unsigned avail=f->size-off;if(n>avail)n=avail;memcpy(out,f->data+off,n);return (int)n;}
static int sz(int fd,uint32_t *n){assert(fd>=0&&fd<8);*n=files[fd].size;return 0;}
static int cl(int fd){assert(fd>=0&&fd<8);closes++;return 0;}
static const VtbIo io={op,rd,sz,cl};static VtbState state;static VtbReply r;
static int run(int pid,const char *title,unsigned cmd,unsigned ticket,unsigned off,unsigned len){VtbRequest q={VTB_ABI,cmd,ticket,off,len};vtb_run_title(&state,&io,pid,title,&q,&r);return r.status;}
static unsigned probes;
static int probe(void){probes++;return run(1,"PCSG01157",VTB_PROBE,0,0,0);}
int main(int argc,char **argv){assert(argc==3);FILE *f=fopen(argv[1],"rb");assert(f);nb=(unsigned)fread(archive,1,sizeof(archive),f);assert(feof(f)&&!fclose(f));f=fopen(argv[2],"rb");assert(f);nc=(unsigned)fread(custom,1,sizeof(custom),f);assert(feof(f)&&!fclose(f));
    assert(vto_selection_encode(sel_a,1,"p0000000000000001")&&vto_selection_encode(sel_b,2,"p0000000000000002"));memcpy(db_a,"SQLite format 3\0",16);db_a[16]=16;db_a[18]=db_a[19]=1;memcpy(db_b,db_a,sizeof(db_a));db_a[100]=11;db_b[100]=33;
    files[0]=(File){VTB_ROOT_PREFIX "PCSG01157/selection.a",sel_a,sizeof(sel_a)};files[1]=(File){VTB_ROOT_PREFIX "PCSG01157/p0000000000000001/index.sqlite",db_a,sizeof(db_a)};
    files[2]=(File){VTB_ROOT_PREFIX "PCSG00992/selection.a",sel_b,sizeof(sel_b)};files[3]=(File){VTB_ROOT_PREFIX "PCSG00992/p0000000000000002/index.sqlite",db_b,sizeof(db_b)};
    files[4]=(File){VTB_PROFILE_PATH,archive,nb};files[5]=(File){VTB_HOOK_ROOT "custom/PCSG00992.vjhook",custom,nc};files[6]=(File){"ux0:patch/PCSG00992/sce_sys/param.sfo",sfo,sizeof(sfo)};
    assert(vto_policy_encode(policy,1,0,1));files[7]=(File){VTB_ROOT_PREFIX "PCSG00992/policy.a",policy,sizeof(policy)};
    vtb_init(&state);assert(!vtb_title_allowed("NPXS10015")&&!vtb_title_allowed("../evil!!")&&vtb_title_allowed("PCSG00992")&&vtb_title_allowed("DELT00001"));
    assert(run(1,"NPXS10015",VTB_PROFILE,0,0,0)==VTB_DENIED&&!opens);
    assert(run(1,"PCSG01157",VTB_POLICY,0,0,0)==0&&r.length==2&&r.data[0]==1&&!r.data[1]);assert(run(2,"PCSG00992",VTB_POLICY,0,0,0)==0&&r.length==2&&!r.data[0]&&r.data[1]==1);
    assert(run(2,"PCSG00992",VTB_POLICY,0,1,0)==VTB_INVALID);policy[15]^=1;assert(run(2,"PCSG00992",VTB_POLICY,0,0,0)==VTB_FORMAT);policy[15]^=1;
    assert(vto_policy_encode(policy,2,1,80));assert(run(2,"PCSG00992",VTB_POLICY,0,0,0)==0&&r.data[0]==1&&r.data[1]==80&&r.generation==2);assert(vto_policy_encode(policy,1,0,1));
    unsigned before=opens;assert(vth_startup_gate(0,VTH_OFF,probe)==VTH_START_DISABLED&&!probes&&opens==before);
    assert(vth_startup_gate(VTB_FORMAT,VTH_AUTO,probe)==VTB_FORMAT&&!probes);
    File selection=files[0],index=files[1];files[0].path=0;
    assert(vth_startup_gate(0,VTH_AUTO,probe)==VTB_NO_SELECTION&&probes==1&&opens==before&&state.fd<0&&!state.owner&&!state.next);
    files[1].path=0;assert(vth_startup_gate(0,VTH_MANUAL,probe)==VTB_NO_SELECTION&&opens==before);files[1]=index;
    files[0]=selection;sel_a[0]^=1;assert(vth_startup_gate(0,VTH_AUTO,probe)==VTB_FORMAT&&state.fd<0&&!state.owner);sel_a[0]^=1;
    files[1].path=0;assert(vth_startup_gate(0,VTH_AUTO,probe)==VTB_IO&&state.fd<0&&!state.owner);files[1]=index;
    db_a[0]^=1;assert(vth_startup_gate(0,VTH_AUTO,probe)==VTB_FORMAT&&state.fd<0&&!state.owner);db_a[0]^=1;
    assert(vth_startup_gate(0,VTH_AUTO,probe)==0&&state.fd<0&&!state.owner&&!state.next&&opens==closes);
    assert(run(1,"PCSG01157",VTB_PROBE,0,1,0)==VTB_INVALID);
    assert(run(1,"NPXS10015",VTB_PROBE,0,0,0)==VTB_DENIED);
    assert(run(1,"PCSG01157",VTB_OPEN,0,0,0)==0&&r.generation==1);unsigned t=r.ticket;
    assert(run(1,"PCSG01157",VTB_PROBE,0,0,0)==VTB_BUSY&&state.ticket==t);
    assert(run(1,"PCSG00992",VTB_READ,t,100,1)==VTB_STALE);assert(run(2,"PCSG00992",VTB_OPEN,0,0,0)==VTB_BUSY);assert(run(2,"PCSG00992",VTB_PROFILE,0,0,0)==VTB_BUSY);
    assert(run(1,"PCSG01157",VTB_PROFILE,0,0,0)==0&&!memcmp(r.data+8,"PCSG01157",9));assert(run(1,"PCSG01157",VTB_READ,t,100,1)==0&&r.data[0]==11);assert(run(1,"PCSG01157",VTB_CLOSE,t,0,0)==0);
    assert(run(2,"PCSG00992",VTB_OPEN,0,0,0)==0&&r.generation==2);t=r.ticket;assert(run(2,"PCSG00992",VTB_READ,t,100,1)==0&&r.data[0]==33);
    assert(run(2,"PCSG00992",VTB_PROFILE,0,0,0)==0&&!memcmp(r.data+8,"PCSG00992",9));assert(run(2,"PCSG00992",VTB_CUSTOM_PROFILE,0,0,0)==0&&r.length==nc&&!memcmp(r.data,custom,nc));
    assert(run(2,"PCSG00992",VTB_SFO,0,VTB_SFO_UX_PATCH,0)==0&&r.length==3&&!memcmp(r.data,sfo,3));assert(run(2,"PCSG00992",VTB_SFO,0,100,0)==VTB_INVALID);assert(run(2,"PCSG00992",VTB_SC3,0,0,1)==VTB_NO_SELECTION);
    assert(run(2,"PCSG00992",VTB_CLOSE,t,0,0)==0);assert(run(3,"PCSG01157",VTB_CUSTOM_PROFILE,0,0,0)==VTB_NO_SELECTION);
    assert(opens==closes);puts("generic broker: startup gate, no selection/disabled/corrupt/missing/valid pack, per-title isolation, owner/ticket, profiles, handle cleanup PASS");return 0;
}
