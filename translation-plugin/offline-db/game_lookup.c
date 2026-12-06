#include "game_lookup.h"
#include "scoped_vfs.h"
#include <string.h>
#ifdef VTO_BROKER_CLIENT
#include "broker_client.h"
#endif
#ifdef VTO_VITA
#include <psp2/io/fcntl.h>
#include <psp2/kernel/sysmem.h>
#include "../native-capture/capture_protocol.h"
#else
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#endif
#define PATH_CAP 768
static int title_ok(const char *s){if(!s||strlen(s)!=9)return 0;for(unsigned i=0;i<9;i++)if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')))return 0;return 1;}
static int join(char out[PATH_CAP],const char *a,const char *b){size_t x=strlen(a),y=strlen(b);if(x+y+2>PATH_CAP)return 0;memcpy(out,a,x);out[x]='/';memcpy(out+x+1,b,y+1);return 1;}
#ifndef VTO_BROKER_CLIENT
static int ro_open(const char *p){
#ifdef VTO_VITA
    return sceIoOpen(p,SCE_O_RDONLY,0);
#else
    int fd=open(p,O_RDONLY);return fd<0?-errno:fd;
#endif
}
static int ro_read(int fd,void *p,unsigned n){
#ifdef VTO_VITA
    return sceIoRead(fd,p,n);
#else
    ssize_t r=read(fd,p,n);return r<0?-errno:(int)r;
#endif
}
static void ro_close(int fd){
#ifdef VTO_VITA
    sceIoClose(fd);
#else
    close(fd);
#endif
}
static VtoSelection read_slot(const char *p,int *rc){unsigned char b[33];unsigned n=0;VtoSelection empty={0};int fd=ro_open(p);*rc=fd<0?fd:0;if(fd<0)return empty;while(n<sizeof(b)){int k=ro_read(fd,b+n,sizeof(b)-n);if(k<0){*rc=k;break;}if(!k)break;if((unsigned)k>sizeof(b)-n){*rc=-1;break;}n+=(unsigned)k;}ro_close(fd);if(*rc<0)return empty;VtoSelection s=vto_selection_parse(b,n);if(!s.valid)*rc=-2;return s;}
#endif
static void release_engine(VtoGameLookup *g){vto_worker_close(&g->worker);vto_session_end(&g->session);
#ifdef VTO_BROKER_CLIENT
    vtb_client_close();
#endif
#ifdef VTO_VITA
    if(g->heap_id>=0){if(sqlite3_shutdown()==SQLITE_OK&&sqlite3_config(SQLITE_CONFIG_HEAP,0,0,0)==SQLITE_OK){sceKernelFreeMemBlock(g->heap_id);g->heap_id=-1;g->heap=0;}}
#endif
}
int vto_game_open(VtoGameLookup *g,const char *root,const char *title,uint32_t epoch){
    if(!g)return 0;
    memset(g,0,sizeof(*g));g->heap_id=-1;
    if(!root||!title_ok(title)||!epoch){g->state=VTO_GAME_NO_SELECTION;g->detail=-1;return 0;}
    char parent[PATH_CAP],dir[PATH_CAP],pack[PATH_CAP],db[PATH_CAP];
#ifdef VTO_BROKER_CLIENT
    static VtbReply info;
    if(strcmp(root,"ux0:data/VitaTranslateOffline")
#ifndef VTH_GENERIC_HOOKS
       ||strcmp(title,VTB_TITLE)
#endif
       ){g->state=VTO_GAME_NO_SELECTION;g->detail=VTB_DENIED;return 0;}
    int br=vtb_client_open_for(title,&info);g->slot_a=info.slot_a;g->slot_b=info.slot_b;
    if(br){g->state=br==VTB_NO_SELECTION?VTO_GAME_NO_SELECTION:VTO_GAME_OPEN_DENIED;g->detail=info.detail?info.detail:br;return 0;}
    g->generation=info.generation;memcpy(g->pack,info.pack,sizeof(g->pack));
    if(!join(parent,root,"index")||!join(dir,parent,title)||!join(pack,dir,g->pack)||!join(db,pack,"index.sqlite")){g->state=VTO_GAME_DB_ERROR;g->detail=VTB_FORMAT;release_engine(g);return 0;}
#else
    char a[PATH_CAP],b[PATH_CAP];
    if(!join(parent,root,"index")||!join(dir,parent,title)||!join(a,dir,"selection.a")||!join(b,dir,"selection.b")){g->state=VTO_GAME_NO_SELECTION;g->detail=-1;return 0;}
    VtoSelection sa=read_slot(a,&g->slot_a),sb=read_slot(b,&g->slot_b),s=vto_selection_latest(sa,sb);
    if(!s.valid){g->state=VTO_GAME_NO_SELECTION;g->detail=g->slot_a;return 0;}
    g->generation=s.gen;memcpy(g->pack,s.id,sizeof(g->pack));
    if(!join(pack,dir,s.id)||!join(db,pack,"index.sqlite")){g->state=VTO_GAME_DB_ERROR;g->detail=-1;return 0;}
    /* Real permission check before allocating SQLite memory; never alter
     * sandbox permissions or fall back to a different pack. */
    int fd=ro_open(db);if(fd<0){g->state=VTO_GAME_OPEN_DENIED;g->detail=fd;return 0;}
    unsigned char h[100];int n=ro_read(fd,h,sizeof(h));ro_close(fd);
    if(n!=(int)sizeof(h)||memcmp(h,"SQLite format 3\0",16)||h[18]!=1||h[19]!=1){g->state=VTO_GAME_DB_ERROR;g->detail=n<0?n:-2;return 0;}
#endif
#ifdef VTO_VITA
    SceKernelFreeMemorySizeInfo mem={0};mem.size=sizeof(mem);
    if(sceKernelGetFreeMemorySize(&mem)<0||!vtc_fits(mem.size_user,VTO_GAME_HEAP_BYTES)){g->state=VTO_GAME_LOW_MEMORY;release_engine(g);return 0;}
    g->heap_id=sceKernelAllocMemBlock("vtLookupHeap",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,VTO_GAME_HEAP_BYTES,0);
    if(g->heap_id<0||sceKernelGetMemBlockBase(g->heap_id,&g->heap)<0){g->state=VTO_GAME_LOW_MEMORY;g->detail=g->heap_id;release_engine(g);return 0;}
    int rc=sqlite3_config(SQLITE_CONFIG_HEAP,g->heap,(int)VTO_GAME_HEAP_BYTES,64);
    if(rc!=SQLITE_OK){g->state=VTO_GAME_ENGINE;g->detail=rc;release_engine(g);return 0;}
#endif
    if(!vto_vfs_readonly(root)||sqlite3_initialize()!=SQLITE_OK){g->state=VTO_GAME_ENGINE;g->detail=-1;release_engine(g);return 0;}
    if(vto_worker_bind(&g->worker,db,title,epoch)!=VTO_EXACT||!vto_session_begin(&g->session,epoch)){g->state=VTO_GAME_DB_ERROR;g->detail=vto_vfs_last_io();release_engine(g);return 0;}
    g->state=VTO_GAME_READY;return 1;
}
int vto_game_line(VtoGameLookup *g,const char *k,size_t n){
    if(!g||g->state!=VTO_GAME_READY)return 0;
    if(vto_session_dialogue(&g->session,k,n)<=0)return 0;
    if(!vto_session_take(&g->session,&g->request)||!vto_worker_query(&g->worker,&g->request,&g->reply)||!vto_session_accept(&g->session,&g->reply))return 0;
    g->queries++;return 1;
}
void vto_game_close(VtoGameLookup *g){if(!g)return;release_engine(g);g->state=VTO_GAME_IDLE;}
