/* Dedicated admin connection. No plaintext fallback, no game capture token. */
#include <psp2/net/net.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/rng.h>
#include <stdint.h>
#include <string.h>
#include <bearssl.h>
#ifdef PSV_DESKTOP
#include "../native-capture/network_config.h"
static VtcNetworkConfig network;
#define ADMIN_TOKEN network.token
#define ADMIN_HOST network.host
#define ADMIN_PORT (((unsigned)network.port[0]<<8)|network.port[1])
#define admin_point network.point
#else
#include "admin_config.h"
#endif
#include "admin_client.h"
static unsigned char netmem[128*1024] __attribute__((aligned(4096)));
static int initialized,owned,fd=-1;
static uint64_t end;
static br_ssl_client_context client;
static br_x509_minimal_context unused;
static br_x509_knownkey_context pin;
static br_sslio_context io;
static unsigned char buf[BR_SSL_BUFSIZE_BIDI];
static int waitfd(unsigned ev){
    int ep=sceNetEpollCreate("vtAdmin",0);if(ep<0)return -1;
    SceNetEpollEvent e={0};e.events=ev;e.data.fd=fd;int rc=-1;
    if(sceNetEpollControl(ep,SCE_NET_EPOLL_CTL_ADD,fd,&e)>=0){
        while((uint64_t)sceKernelGetSystemTimeWide()<end){
            SceNetEpollEvent ready={0};int n=sceNetEpollWait(ep,&ready,1,0);
            if(n>0){if(ready.events&ev)rc=0;break;}
            if(n<0&&n!=(int)SCE_NET_ERROR_EINTR)break;
            sceKernelDelayThread(10000);
        }
    }
    sceNetEpollDestroy(ep);return rc;
}
static int lowread(void *ctx,unsigned char *p,size_t n){
    (void)ctx;
    while((uint64_t)sceKernelGetSystemTimeWide()<end){
        int rc=sceNetRecv(fd,p,n,0);if(rc>0)return rc;
        if(rc!=(int)SCE_NET_ERROR_EAGAIN&&rc!=(int)SCE_NET_ERROR_EINTR)return -1;
        if(waitfd(SCE_NET_EPOLLIN)<0)return -1;
    }return -1;
}
static int lowwrite(void *ctx,const unsigned char *p,size_t n){
    (void)ctx;
    while((uint64_t)sceKernelGetSystemTimeWide()<end){
        int rc=sceNetSend(fd,p,n,0);if(rc>0)return rc;
        if(rc!=(int)SCE_NET_ERROR_EAGAIN&&rc!=(int)SCE_NET_ERROR_EINTR)return -1;
        if(waitfd(SCE_NET_EPOLLOUT)<0)return -1;
    }return -1;
}
static int open_tls(void){
    if(!initialized){
        if(sceSysmoduleIsLoaded(SCE_SYSMODULE_NET)<0&&sceSysmoduleLoadModule(SCE_SYSMODULE_NET)<0)return -1;
        fd=sceNetSocket("vtAdmin",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,SCE_NET_IPPROTO_TCP);
        if(fd==(int)SCE_NET_ERROR_ENOTINIT){
            SceNetInitParam p={netmem,sizeof(netmem),0};if(sceNetInit(&p)<0)return -1;
            owned=1;
        }else if(fd>=0)sceNetSocketClose(fd);
        initialized=1;
    }
    fd=sceNetSocket("vtAdmin",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,SCE_NET_IPPROTO_TCP);
    if(fd<0)return -1;
    end=sceKernelGetSystemTimeWide()+12000000u;
    int one=1;if(sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&one,sizeof(one))<0)return -1;
    SceNetSockaddrIn a={0};a.sin_len=sizeof(a);a.sin_family=SCE_NET_AF_INET;
    int rc;
#ifdef PSV_DESKTOP
    if(vtc_ipv4(ADMIN_HOST,(unsigned char*)&a.sin_addr)<0){
        int r=sceNetResolverCreate("vtAdminDNS",0,0);
        if(r<0)return -1;
        rc=sceNetResolverStartNtoa(r,ADMIN_HOST,&a.sin_addr,2000000,1,0);
        sceNetResolverDestroy(r);if(rc<0)return -1;
    }
#elif defined(ADMIN_IPV4_BYTES)
    const uint8_t host[4]=ADMIN_IPV4_BYTES;uint8_t *ip=(uint8_t*)&a.sin_addr;
    for(unsigned i=0;i<4;i++)ip[i]=host[i];
#else
    int r=sceNetResolverCreate("vtAdminDNS",0,0);if(r<0)return -1;
    rc=sceNetResolverStartNtoa(r,ADMIN_HOST,&a.sin_addr,2000000,1,0);sceNetResolverDestroy(r);if(rc<0)return -1;
#endif
    uint8_t *port=(uint8_t*)&a.sin_port;port[0]=ADMIN_PORT>>8;port[1]=ADMIN_PORT&255;
    rc=sceNetConnect(fd,(const SceNetSockaddr*)&a,sizeof(a));
    if(rc<0&&rc!=(int)SCE_NET_ERROR_EISCONN){
        if(rc!=(int)SCE_NET_ERROR_EINPROGRESS&&rc!=(int)SCE_NET_ERROR_EALREADY&&rc!=(int)SCE_NET_ERROR_EAGAIN)return -1;
        if(waitfd(SCE_NET_EPOLLOUT)<0)return -1;
        int err=0;unsigned n=sizeof(err);if(sceNetGetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_ERROR,&err,&n)<0||err)return -1;
    }
    unsigned char seed[32];if(sceKernelGetRandomNumber(seed,sizeof(seed))<0)return -1;
    static const uint16_t suites[]={BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256};
    static const br_ec_public_key pk={BR_EC_secp256r1,(unsigned char*)admin_point,sizeof(admin_point)};
    br_ssl_client_init_full(&client,&unused,0,0);
    br_x509_knownkey_init_ec(&pin,&pk,BR_KEYTYPE_SIGN);
    br_ssl_engine_set_x509(&client.eng,&pin.vtable);
    br_ssl_engine_set_versions(&client.eng,BR_TLS12,BR_TLS12);
    br_ssl_engine_set_suites(&client.eng,suites,1);
    br_ssl_engine_set_buffer(&client.eng,buf,sizeof(buf),1);
    br_ssl_engine_inject_entropy(&client.eng,seed,sizeof(seed));memset(seed,0,sizeof(seed));
    if(!br_ssl_client_reset(&client,ADMIN_HOST,0))return -1;
    br_sslio_init(&io,&client.eng,lowread,0,lowwrite,0);return 0;
}
static unsigned u32(const unsigned char *p){return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];}
int admin_request(unsigned action,const char *key,unsigned index,AdminStatus *status){
    unsigned char req[195]={0},reply[66]={0};unsigned n=69;int rc=-1;
    if(action!=1&&action!=3&&action!=4)return -1;
#ifdef PSV_DESKTOP
#ifdef VTC_RELEASE_PRE2
    if(vtc_network_load("ux0:data/vitatranslate-admin.v11.bin",&network)<0)return -1;
#else
    if(vtc_network_load("ux0:data/vitatranslate-admin.bin",&network)<0)return -1;
#endif
#endif
    memcpy(req,"VTK2",4);memcpy(req+4,ADMIN_TOKEN,64);req[68]=" GAUD"[action];
    if(key)return -1;
    if(action==3||action==4){if(index>7)return -1;req[69]=(unsigned char)index;n=70;}
    if(open_tls()==0&&br_sslio_write_all(&io,req,n)==0&&br_sslio_flush(&io)==0&&br_sslio_read_all(&io,reply,sizeof(reply))==0&&reply[0]=='K'){
        memcpy(status->suffix,reply+1,4);status->suffix[4]=0;
        for(unsigned i=0;i<7;i++)status->v[i]=u32(reply+5+4*i);
        status->count=reply[33];
        if(status->count<=8){
            for(unsigned i=0;i<8;i++){memcpy(status->keys[i],reply+34+4*i,4);status->keys[i][4]=0;}
            rc=0;
        }
    }
    if(fd>=0)sceNetSocketClose(fd);
    fd=-1;
    volatile unsigned char *p=req;for(unsigned i=0;i<sizeof(req);i++)p[i]=0;
    return rc;
}
void admin_shutdown(void){if(owned)sceNetTerm();initialized=owned=0;}
