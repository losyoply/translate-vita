#include "broker_client.h"
#include "selection_record.h"
#include <string.h>
#ifdef VTO_WEAK_BROKER
#include "vjo_import.h"
#endif
static VtbReply reply;
static uint32_t ticket,size,generation;
static char pack[20],path[sizeof(VTB_ROOT)+1+17+sizeof("/index.sqlite")];
static int call(unsigned op,uint32_t off,unsigned n){VtbRequest q={VTB_ABI,op,ticket,off,n};memset(&reply,0,sizeof(reply));
#ifdef VTO_WEAK_BROKER
    if(!VJO_IMPORT_READY(vtoBrokerCall))return VTB_NOT_LINKED;
#endif
    int rc=vtoBrokerCall(&q,&reply);if(rc)return rc;if(reply.abi!=VTB_ABI)return VTB_FORMAT;return reply.status;}
void vtb_client_close(void){if(ticket)call(VTB_CLOSE,0,0);ticket=size=generation=0;memset(pack,0,sizeof(pack));memset(path,0,sizeof(path));}
int vtb_client_open(VtbReply *out){vtb_client_close();int rc=call(VTB_OPEN,0,0);if(out)*out=reply;if(rc)return rc;if(!reply.ticket||!reply.generation||reply.size<4096||reply.size>VTB_MAX_DB||reply.size%4096||reply.pack[17]||reply.pack[18]||reply.pack[19]||!vto_pack_id(reply.pack)||reply.length){ticket=reply.ticket;vtb_client_close();return VTB_FORMAT;}
    ticket=reply.ticket;size=reply.size;generation=reply.generation;memcpy(pack,reply.pack,sizeof(pack));size_t n=sizeof(VTB_ROOT)-1;memcpy(path,VTB_ROOT,n);path[n++]='/';memcpy(path+n,pack,17);n+=17;memcpy(path+n,"/index.sqlite",sizeof("/index.sqlite"));return 0;
}
int vtb_client_matches(const char *p){return ticket&&p&&!strcmp(p,path);}
uint32_t vtb_client_size(void){return size;}
int vtb_client_read(void *p,unsigned n,uint32_t off){if(!ticket||!p||off>size||n>size-off)return VTB_INVALID;unsigned done=0;while(done<n){unsigned k=n-done;if(k>VTB_PAGE)k=VTB_PAGE;int rc=call(VTB_READ,off+done,k);if(rc)return rc;if(reply.ticket!=ticket||reply.size!=size||reply.generation!=generation||memcmp(reply.pack,pack,sizeof(pack))||reply.length!=k)return VTB_FORMAT;memcpy((unsigned char*)p+done,reply.data,k);done+=k;}return 0;}
