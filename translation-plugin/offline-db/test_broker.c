#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "broker_core.h"
#include "broker_client.h"
#include "game_lookup.h"
#include "scoped_vfs.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Host mock uses the exact broker core and maps only its fixed path
 * prefix to an isolated fixture. No simulation of the Vita kernel API. */
static const char *fixture;
static VtbState state;
static int open_count,close_count,read_count,fail_read;
static int open_ro(const char *p){char local[1024];size_t prefix=sizeof(VTB_ROOT)-1;assert(!strncmp(p,VTB_ROOT,prefix)&&p[prefix]=='/');assert(!strstr(p,".."));int n=snprintf(local,sizeof(local),"%s%s",fixture,p+prefix);assert(n>0&&n<(int)sizeof(local));int fd=open(local,O_RDONLY|O_NOFOLLOW);if(fd<0)return -errno;open_count++;return fd;}
static int read_at(int fd,void *p,unsigned n,uint32_t off){read_count++;if(fail_read){fail_read=0;return -EIO;}ssize_t rc=pread(fd,p,n,off);return rc<0?-errno:(int)rc;}
static int size_of(int fd,uint32_t *n){struct stat st;if(fstat(fd,&st))return -errno;if(!S_ISREG(st.st_mode)||st.st_size<0||(uint64_t)st.st_size>VTB_MAX_DB)return VTB_FORMAT;*n=(uint32_t)st.st_size;return 0;}
static int close_ro(int fd){close_count++;return close(fd);}
static const VtbIo io={open_ro,read_at,size_of,close_ro};
static VtbReply r;
static VtoGameLookup game;
int vtoBrokerCall(const VtbRequest *q,VtbReply *out){vtb_run(&state,&io,101,q,out);return 0;}
static int run(int pid,unsigned op,uint32_t ticket,uint32_t off,uint32_t n){VtbRequest q={VTB_ABI,op,ticket,off,n};vtb_run(&state,&io,pid,&q,&r);return r.status;}
int main(int argc,char **argv){assert(argc==2);fixture=argv[1];vtb_init(&state);
    assert(run(0,VTB_OPEN,0,0,0)==VTB_INVALID&&open_count==0);
    assert(run(101,VTB_OPEN,1,0,0)==VTB_INVALID&&open_count==0);
    assert(run(101,VTB_OPEN,0,0,0)==0&&r.generation==2&&r.ticket&&r.size>=4096);
    uint32_t ticket=r.ticket,size=r.size;assert(!strcmp(r.pack,"p0000000000000002"));
    assert(run(202,VTB_OPEN,0,0,0)==VTB_BUSY);assert(run(202,VTB_READ,ticket,0,100)==VTB_STALE);
    assert(run(101,VTB_READ,ticket+1,0,100)==VTB_STALE);
    int before=read_count;assert(run(101,VTB_READ,ticket,0,VTB_PAGE+1)==VTB_INVALID);assert(run(101,VTB_READ,ticket,UINT32_MAX,1)==VTB_INVALID);assert(run(101,VTB_READ,ticket,size-1,2)==VTB_INVALID);assert(run(101,VTB_READ,ticket,0,0)==VTB_INVALID);assert(before==read_count);
    assert(run(101,VTB_READ,ticket,0,100)==0&&r.length==100&&!memcmp(r.data,"SQLite format 3\0",16));assert(run(101,VTB_CLOSE,ticket,0,0)==0);assert(run(101,VTB_READ,ticket,0,1)==VTB_STALE&&open_count==close_count);
    assert(run(101,VTB_OPEN,0,0,0)==0&&r.ticket!=ticket);ticket=r.ticket;fail_read=1;assert(run(101,VTB_READ,ticket,0,100)==VTB_IO&&r.length==0&&state.fd<0&&open_count==close_count);
    assert(vto_game_open(&game,"ux0:data/VitaTranslateOffline",VTB_TITLE,1));assert(game.generation==2);const char *key="ねぇ、待って～！";assert(vto_game_line(&game,key,strlen(key)));assert(game.session.shown.status==VTO_REPLY_EXACT);const char *expected="喂，等等～！";assert(game.session.shown.length==strlen(expected)&&!memcmp(game.session.shown.text,expected,strlen(expected)));assert(!vto_game_line(&game,key,strlen(key)));assert(vto_game_line(&game,"not present",11)&&game.session.shown.status==VTO_REPLY_MISSING);vto_game_close(&game);assert(open_count==close_count);
    assert(!vto_game_open(&game,"ux0:data/VitaTranslateOffline","PCSG00001",2));
    char p[1024];snprintf(p,sizeof(p),"%s/selection.b",fixture);int fd=open(p,O_WRONLY|O_TRUNC);assert(fd>=0&&write(fd,"bad",3)==3&&!close(fd));assert(run(101,VTB_OPEN,0,0,0)==0&&r.generation==1&&!strcmp(r.pack,"p0000000000000001"));assert(run(101,VTB_CLOSE,r.ticket,0,0)==0);
    snprintf(p,sizeof(p),"%s/selection.a",fixture);fd=open(p,O_WRONLY|O_TRUNC);assert(fd>=0&&write(fd,"bad",3)==3&&!close(fd));assert(run(101,VTB_OPEN,0,0,0)==VTB_NO_SELECTION&&open_count==close_count);
    puts("broker: fixed paths, owner/ticket, bounds, I/O failure, exact/miss, dedup, corrupt-slot fallback, handle cleanup PASS");return 0;
}
