#include "broker_client.h"
#include "selection_record.h"
#include "prefs_record.h"
#include "fuzzy_policy.h"
#include <string.h>
#ifdef VTO_WEAK_BROKER
#include "vjo_import.h"
#endif
static VtbReply reply;
static uint32_t ticket,size,generation;
static char pack[20],path[sizeof(VTB_ROOT)+1+17+sizeof("/index.sqlite")];
static int call(unsigned op,uint32_t off,unsigned n){VtbRequest q={VTB_ABI,op,op>=VTB_PROFILE?0:ticket,off,n};memset(&reply,0,sizeof(reply));
#ifdef VTO_WEAK_BROKER
    if(!VJO_IMPORT_READY(vtoBrokerCall))return VTB_NOT_LINKED;
#endif
    int rc=vtoBrokerCall(&q,&reply);if(rc)return rc;if(reply.abi!=VTB_ABI)return VTB_FORMAT;return reply.status;}
void vtb_client_close(void){if(ticket)call(VTB_CLOSE,0,0);ticket=size=generation=0;memset(pack,0,sizeof(pack));memset(path,0,sizeof(path));}
int vtb_client_open_for(const char *title,VtbReply *out){vtb_client_close();if(!title||strlen(title)!=9)return VTB_INVALID;for(unsigned i=0;i<9;i++)if(!((title[i]>='A'&&title[i]<='Z')||(title[i]>='0'&&title[i]<='9')))return VTB_INVALID;int rc=call(VTB_OPEN,0,0);if(out)*out=reply;if(rc)return rc;if(!reply.ticket||!reply.generation||reply.size<4096||reply.size>VTB_MAX_DB||reply.size%4096||reply.pack[17]||reply.pack[18]||reply.pack[19]||!vto_pack_id(reply.pack)||reply.length){ticket=reply.ticket;vtb_client_close();return VTB_FORMAT;}
    ticket=reply.ticket;size=reply.size;generation=reply.generation;memcpy(pack,reply.pack,sizeof(pack));size_t n=sizeof(VTB_ROOT_PREFIX)-1;memcpy(path,VTB_ROOT_PREFIX,n);memcpy(path+n,title,9);n+=9;path[n++]='/';memcpy(path+n,pack,17);n+=17;memcpy(path+n,"/index.sqlite",sizeof("/index.sqlite"));return 0;
}
int vtb_client_open(VtbReply *out){return vtb_client_open_for(VTB_TITLE,out);}
int vtb_client_profile(int custom,void *out,unsigned cap){if(!out||!cap||cap>1024)return VTB_INVALID;int rc=call(custom?VTB_CUSTOM_PROFILE:VTB_PROFILE,0,0);if(rc)return rc;if(!reply.length||reply.length>cap)return VTB_FORMAT;memcpy(out,reply.data,reply.length);return (int)reply.length;}
int vtb_client_sc3(void *out,unsigned bytes){if(!out||!bytes||bytes>16384)return VTB_INVALID;for(unsigned off=0;off<bytes;){unsigned n=bytes-off;if(n>VTB_PAGE)n=VTB_PAGE;int rc=call(VTB_SC3,off,n);if(rc)return rc;if(reply.size!=bytes||reply.length!=n)return VTB_FORMAT;memcpy((unsigned char*)out+off,reply.data,n);off+=n;}return 0;}
int vtb_client_sfo(unsigned location,void *out,unsigned cap){if(!out||!cap||location>VTB_SFO_GRO_APP)return VTB_INVALID;int rc=call(VTB_SFO,location,0);if(rc)return rc;if(!reply.length||reply.length>VTB_PAGE||reply.length>cap||reply.size!=reply.length)return VTB_FORMAT;memcpy(out,reply.data,reply.length);return (int)reply.length;}
int vtb_client_policy(unsigned *mode,unsigned *fuzzy){if(!mode||!fuzzy)return VTB_INVALID;int rc=call(VTB_POLICY,0,0);if(rc)return rc;if(reply.length!=2||reply.data[0]>3||!vto_fuzzy_setting_valid(reply.data[1]))return VTB_FORMAT;*mode=reply.data[0];*fuzzy=reply.data[1];return 0;}
int vtb_client_policy_revision(unsigned *mode,unsigned *fuzzy,uint32_t *gen){int rc=vtb_client_policy(mode,fuzzy);if(!rc&&gen)*gen=reply.generation;return rc;}
int vtb_client_probe(void){int rc=call(VTB_PROBE,0,0);if(rc)return rc;return reply.ticket||reply.length||reply.size||reply.generation?VTB_FORMAT:0;}
/* Independent reply buffer: settings thread never touches the Hook owner's
 * SQLite session or its shared reply. */
int vtb_client_prefs(uint32_t fields[18],int save){
    if(!fields||(save&&!vtp_valid(fields)))return VTB_INVALID;
#ifdef VTO_WEAK_BROKER
    if(!VJO_IMPORT_READY(vtoBrokerCall))return VTB_NOT_LINKED;
#endif
    VtbPrefsRequest q={{VTB_ABI,save?VTB_PREFS_SET:VTB_PREFS_GET,0,0,0},{0}};VtbReply r;
    if(save)memcpy(q.fields,fields,sizeof(q.fields));
    int rc=vtoBrokerCall(&q.header,&r);if(rc)return rc;if(r.abi!=VTB_ABI)return VTB_FORMAT;if(r.status)return r.status;
    if(!save){VtpRecord p=vtp_parse(r.data,r.length);if(!p.valid)return VTB_FORMAT;memcpy(fields,p.fields,sizeof(p.fields));}return 0;
}
int vtb_client_matches(const char *p){return ticket&&p&&!strcmp(p,path);}
uint32_t vtb_client_size(void){return size;}
int vtb_client_read(void *p,unsigned n,uint32_t off){if(!ticket||!p||off>size||n>size-off)return VTB_INVALID;unsigned done=0;while(done<n){unsigned k=n-done;if(k>VTB_PAGE)k=VTB_PAGE;int rc=call(VTB_READ,off+done,k);if(rc)return rc;if(reply.ticket!=ticket||reply.size!=size||reply.generation!=generation||memcmp(reply.pack,pack,sizeof(pack))||reply.length!=k)return VTB_FORMAT;memcpy((unsigned char*)p+done,reply.data,k);done+=k;}return 0;}
