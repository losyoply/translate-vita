/* Normal Vita application. No kernel/Shell hooks. Edits only its own
 * per-game plugin entries after explicit confirmation. */
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <psp2/touch.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/pgf.h>
#include <psp2/sysmodule.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "config_edit.h"
#include "manager_labels.h"
#include "admin_client.h"
#ifdef VTC_RELEASE_RC
#include "rc_config.h"
#include "../offline-manager/rule_store.h"
#include "../offline-manager/offline_ui.h"
#include <bearssl.h>
#ifdef VTB_RELEASE_DIGEST
#include "release_cleanup.h"
#include "../offline-db/broker_protocol.h"
#include "vjo_import.h"
#endif
#endif
#ifdef VOU_INTEGRATED
#include "../offline-manager/integrated_view.h"
#include "integrated_nav.h"
#endif
#ifdef PSV_DESKTOP
#include "../native-capture/network_config.h"
#endif

/* User-mode taiHEN reload export, also used by molecularShell. */
extern int taiReloadConfig(void);

#define W 960
#define H 544
#define PITCH 960
#define ROWS 5
#define ENOENT_VITA ((int)0x80010002)
static uint32_t *fb;
static SceFontLibHandle fontlib;
static SceFontHandle font;
static VtcGame games[VTC_TITLE_MAX];
#ifdef VTC_TRIAL_CONFIG_EDIT
static unsigned char baseline_enabled[VTC_TITLE_MAX];
#endif
static char names[VTC_TITLE_MAX][128];
static char original[VTC_CONFIG_MAX],output[VTC_CONFIG_MAX],verify[VTC_CONFIG_MAX];
static unsigned count,selected,first;
static size_t original_len;
static int dirty,confirm,can_write,truncated;
#ifdef VTC_RELEASE_RC
static int setup_pending,reboot_needed;
static char rc_plan[VTC_CONFIG_MAX];
#endif
static const char *config;
static const Label *status=&ml_st_ready;
static char io_detail[96];
static void io_error(const char *step,int rc){snprintf(io_detail,sizeof(io_detail),"%s: %08X",step,(unsigned)rc);}
static AdminStatus quota;
static int api_page,api_valid,api_confirm,api_busy,admin_action;
static unsigned pool_selected;
static const Label *api_message=&ml_api_idle;
static unsigned confirm_button=SCE_CTRL_CIRCLE,back_button=SCE_CTRL_CROSS;

static void init_buttons(void){
    SceAppUtilInitParam init={0};SceAppUtilBootParam boot={0};
    int loaded=sceSysmoduleIsLoaded(SCE_SYSMODULE_APPUTIL)>=0;
    if(!loaded&&sceSysmoduleLoadModule(SCE_SYSMODULE_APPUTIL)<0)return;
    if(sceAppUtilInit(&init,&boot)>=0){
        int value;
        if(sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON,&value)>=0){
            if(value==SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS){confirm_button=SCE_CTRL_CROSS;back_button=SCE_CTRL_CIRCLE;}
            else if(value==SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE){confirm_button=SCE_CTRL_CIRCLE;back_button=SCE_CTRL_CROSS;}
        }
        sceAppUtilShutdown();
    }
    if(!loaded)sceSysmoduleUnloadModule(SCE_SYSMODULE_APPUTIL);
}

static void enter_api(void){api_page=1;api_confirm=0;api_valid=0;admin_action=1;api_busy=1;}
static void enter_pool(void){api_page=3;pool_selected=0;api_confirm=0;admin_action=1;api_busy=1;}
static void pool_use(void){if(api_valid&&pool_selected>0&&pool_selected<quota.count){admin_action=3;api_busy=1;}}
static void pool_delete(void){if(api_valid&&pool_selected>0&&pool_selected<quota.count)api_confirm=2;}
static void accept_delete(void){api_confirm=0;admin_action=4;api_busy=1;}

static void box(int x,int y,int w,int h,uint32_t c){
    c|=0xff000000u;
    if(x<0||y<0||x+w>W||y+h>H||w<0||h<0)return;
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++)fb[j*PITCH+i]=c;
}
static void bitmap(int x,int y,Label a,uint32_t color){
    color|=0xff000000u;
    for(unsigned j=0;j<a.h;j++)for(unsigned i=0;i<a.w;i++)
        if(x+(int)i>=0&&x+(int)i<W&&y+(int)j>=0&&y+(int)j<H&&
            ((a.bits[j*(a.w/8)+i/8]>>(7-i%8))&1u))
            fb[(y+j)*PITCH+x+i]=color;
}
static void center(int x,int y,int w,int h,Label a,uint32_t color){
    bitmap(x+(w-(int)a.w)/2,y+(h-(int)a.h)/2,a,color);
}
static void *font_alloc(void *arg,unsigned n){(void)arg;return malloc(n);}
static void font_free(void *arg,void *p){(void)arg;free(p);}
static void init_font(void){
    if(sceSysmoduleLoadModule(SCE_SYSMODULE_PGF)<0)return;
    SceFontNewLibParams p={0};unsigned err=0;p.numFonts=2;p.allocFunc=font_alloc;p.freeFunc=font_free;
    fontlib=sceFontNewLib(&p,&err);if(!fontlib)return;
    SceFontStyle s={0};s.fontH=18.0f;s.fontV=18.0f;s.fontLanguage=SCE_FONT_LANGUAGE_JAPANESE;s.fontFamily=SCE_FONT_FAMILY_SANS_SERIF;
    int i=sceFontFindOptimumFont(fontlib,&s,&err);
    if(i<0)i=0;
    font=sceFontOpen(fontlib,i,0,&err);
}
static unsigned utf8(const char **p){
    const unsigned char *s=(const unsigned char*)*p;unsigned c=*s++;unsigned n=0;
    if(c>=0xc2&&c<=0xdf){c&=31;n=1;}
    else if(c>=0xe0&&c<=0xef){c&=15;n=2;}
    else if(c>=0xf0&&c<=0xf4){c&=7;n=3;}
    else if(c>=128)c='?';
    for(unsigned i=0;i<n;i++){
        if((*s&0xc0)!=0x80){c='?';break;}
        c=(c<<6)|(*s++&63);
    }
    *p=(const char*)s;return c<=0xffff?c:'?';
}
static void txt(int x,int y,int max,const char *s,uint32_t color){
    color|=0xff000000u;
    if(!font)return;
    int end=x+max;
    while(*s&&x+24<=end){
        unsigned c=utf8(&s);if(c<32)c=' ';
        if(c>=32&&c<127){bitmap(x,y,ml_ascii[c-32],color);x+=12;continue;}
        SceFontCharInfo ci={0};
        if(sceFontGetCharInfo(font,c,&ci)<0){c='?';if(sceFontGetCharInfo(font,c,&ci)<0)continue;}
        unsigned char pixels[64*64]={0};
        SceFontGlyphImage image={0};image.pixelFormat=SCE_FONT_PIXELFORMAT_8;
        image.xPos64=16*64;image.yPos64=40*64;image.bufWidth=64;image.bufHeight=64;image.bytesPerLine=64;image.bufferPtr=(uintptr_t)pixels;
        if(sceFontGetCharGlyphImage(font,c,&image)>=0){
            int l=64,t=64,r=-1,b=-1;
            for(int j=0;j<64;j++)for(int i=0;i<64;i++)if(pixels[j*64+i]>=96){
                if(i<l)l=i;
                if(i>r)r=i;
                if(j<t)t=j;
                if(j>b)b=j;
            }
            if(r>=l&&b>=t){
                int gw=r-l+1,gh=b-t+1,ow=gw,oh=gh;
                if(ow>22||oh>22){int m=ow>oh?ow:oh;ow=ow*22/m;oh=oh*22/m;if(!ow)ow=1;if(!oh)oh=1;}
                for(int j=0;j<oh;j++)for(int i=0;i<ow;i++)if(pixels[(t+j*gh/oh)*64+l+i*gw/ow]>=96){
                    int xx=x+i,yy=y+j+(22-oh)/2;
                    if(xx>=0&&xx<end&&xx<W&&yy>=0&&yy<H)fb[yy*PITCH+xx]=color;
                }
            }
        }
        x+=24;
    }
}
static int read_file(const char *p,void *buf,size_t max,size_t *used){
    SceUID f=sceIoOpen(p,SCE_O_RDONLY,0);if(f<0)return f;
    SceOff len=sceIoLseek(f,0,SCE_SEEK_END);
    if(len<=0||(uint64_t)len>max||sceIoLseek(f,0,SCE_SEEK_SET)<0){sceIoClose(f);return -1;}
    size_t n=0;while(n<(size_t)len){int k=sceIoRead(f,(char*)buf+n,(size_t)len-n);if(k<=0){sceIoClose(f);return -1;}n+=(size_t)k;}
    sceIoClose(f);*used=n;return 0;
}
static int write_file(const char *p,const void *buf,size_t n){
    SceIoStat st;
    int rc=sceIoGetstat(p,&st);
    if(rc!=ENOENT_VITA){io_error("temp stat",rc);return -1;}
    /* The previous exclusive-create flags returned EINVAL on Vita storage.
     * Never truncate an existing
     * file; require absence above and verify the complete contents before
     * replacing the live configuration. */
    SceUID f=sceIoOpen(p,SCE_O_WRONLY|SCE_O_CREAT,0666);
    if(f<0){io_error("temp open",f);return -1;}
    size_t off=0;while(off<n){int k=sceIoWrite(f,(const char*)buf+off,n-off);if(k<=0){io_error("temp write",k);break;}off+=(size_t)k;}
    int sync=sceIoSyncByFd(f,0),close=sceIoClose(f);
    if(off!=n)return -1;
    if(sync<0){io_error("temp sync",sync);return -1;}
    if(close<0){io_error("temp close",close);return -1;}
    return 0;
}
static uint16_t le16(const uint8_t *p){return p[0]|(uint16_t)p[1]<<8;}
static uint32_t le32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int sfo_string(const uint8_t *p,size_t n,const char *key,char *out,size_t cap){
    if(n<20||memcmp(p,"\0PSF",4))return -1;
    uint32_t k=le32(p+8),d=le32(p+12),cnt=le32(p+16);
    if(k>n||d>n||k>d||cnt>(n-20)/16||20u+cnt*16u>k)return -1;
    for(unsigned i=0;i<cnt;i++){
        const uint8_t *e=p+20+16*i;
        uint32_t ko=le16(e),len=le32(e+4),off=le32(e+12);
        if(ko>=d-k||off>n-d||len>n-d-off)continue;
        const char *s=(const char*)p+k+ko;
        if(!memchr(s,0,d-k-ko)||strcmp(s,key))continue;
        if(!len||!memchr(p+d+off,0,len))return -1;
        size_t sz=strnlen((const char*)p+d+off,len);if(sz>=cap)sz=cap-1;
        memcpy(out,p+d+off,sz);out[sz]=0;
        for(size_t j=0;j<sz;j++)if((unsigned char)out[j]<32)out[j]=' ';
        return 0;
    }
    return -1;
}
static void scan(void){
    const char *roots[]={"ux0:app","ur0:app","gro0:app"};
    static uint8_t sfo[65536];char path[128],category[16],id[16];
    count=0;truncated=0;
    for(unsigned r=0;r<3;r++){
        SceUID dir=sceIoDopen(roots[r]);if(dir<0)continue;
        SceIoDirent ent;
        for(;;){
            memset(&ent,0,sizeof(ent));if(sceIoDread(dir,&ent)<=0)break;
            if(!vita_game_id(ent.d_name))continue;
            if(find_game(games,count,ent.d_name,9)>=0)continue;
            snprintf(path,sizeof(path),"%s/%.9s/sce_sys/param.sfo",roots[r],ent.d_name);
            size_t n=0;if(read_file(path,sfo,sizeof(sfo),&n)<0)continue;
            if(sfo_string(sfo,n,"TITLE_ID",id,sizeof(id))<0||strcmp(id,ent.d_name))continue;
            if(sfo_string(sfo,n,"CATEGORY",category,sizeof(category))<0||strncmp(category,"gd",2))continue;
            if(count>=VTC_TITLE_MAX){truncated=1;continue;}
            memcpy(games[count].id,id,10);
            if(sfo_string(sfo,n,"TITLE",names[count],sizeof(names[count]))<0)snprintf(names[count],sizeof(names[count]),"%s",id);
            count++;
        }
        sceIoDclose(dir);
    }
    for(unsigned i=1;i<count;i++)for(unsigned j=i;j>0&&strcmp(names[j-1],names[j])>0;j--){
        VtcGame g=games[j];games[j]=games[j-1];games[j-1]=g;
        char name[128];memcpy(name,names[j],128);memcpy(names[j],names[j-1],128);memcpy(names[j-1],name,128);
    }
    selected=first=0;
}
static int stat_path(const char *path){SceIoStat st;return sceIoGetstat(path,&st);}
/* A directory named config.txt is not a usable taiHEN configuration file.
 * Fall back only for an absent file or a verified directory, not I/O errors. */
static int config_kind(const char *path){
    SceIoStat st;int rc=sceIoGetstat(path,&st);
    if(rc==ENOENT_VITA)return 0;
    if(rc<0)return -1;
    if(SCE_S_ISREG(st.st_mode))return 1;
    if(SCE_S_ISDIR(st.st_mode))return 0;
    return -1;
}
static int leftover(const char *p){
    char tmp[128];snprintf(tmp,sizeof(tmp),"%s.vt-new",p);if(stat_path(tmp)!=ENOENT_VITA)return 1;
    snprintf(tmp,sizeof(tmp),"%s.vt-old",p);return stat_path(tmp)!=ENOENT_VITA;
}
#ifdef VTC_RELEASE_RC
/* Each new release uses immutable, content-versioned destinations. Verify
 * the complete payload before switching taiHEN. Preserve old binaries
 * until a later refresh confirms the matching running broker. */
static const char *const rc_src[]={"app0:rc/plugin.suprx","app0:rc/broker.skprx"};
static const char *rc_dst[]={VTC_PLUGIN,VT_RC_CORE};
#ifdef VTC_RELEASE_PRE2
#include "install_variant.h"
static int rc_variant;
#endif
static unsigned char rc_chunk[8192],rc_check[8192];
#ifdef VT_RC_EXISTING_I4_SHA256
/* Local migration build only: reuse an already validated, installed I4
 * binary verbatim. No access to or export of individual pairing records.
 * The optional digest is passed by the private build, not stored in source. */
static int rc_known_i4(const char *path){
    static const char expected[]=VT_RC_EXISTING_I4_SHA256;
    SceIoStat st;if(sizeof(expected)!=65||sceIoGetstat(path,&st)<0||!SCE_S_ISREG(st.st_mode)||st.st_size<64||st.st_size>4*1024*1024)return 0;
    int fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return 0;
    br_sha256_context ctx;unsigned char digest[32];char hex[65];br_sha256_init(&ctx);unsigned total=0;int ok=1;
    for(;;){int n=sceIoRead(fd,rc_chunk,sizeof(rc_chunk));if(n<0){ok=0;break;}if(!n)break;total+=(unsigned)n;if(total>(unsigned)st.st_size){ok=0;break;}br_sha256_update(&ctx,rc_chunk,(unsigned)n);}
    if(sceIoClose(fd)<0||total!=(unsigned)st.st_size||!ok)return 0;
    br_sha256_out(&ctx,digest);for(unsigned i=0;i<32;i++){static const char digits[]="0123456789abcdef";hex[2*i]=digits[digest[i]>>4];hex[2*i+1]=digits[digest[i]&15];}hex[64]=0;
    return !strcmp(hex,expected);
}
#endif
static const char *rc_source(unsigned i){
#ifdef VTC_RELEASE_PRE2
    if(i==0&&rc_variant==VT_INSTALL_KEEP_AI)return VTC_PLUGIN;
#endif
#ifdef VT_RC_EXISTING_I4_SHA256
    if(i==0){
        if(rc_known_i4(rc_dst[0]))return rc_dst[0];
        const char *old="ux0:data/vitatranslate_offline_trial.suprx";
        if(rc_known_i4(old))return old;
    }
#endif
    return rc_src[i];
}
static int rc_equal(const char *a,const char *b){
    SceIoStat x,y;if(sceIoGetstat(a,&x)<0||sceIoGetstat(b,&y)<0||!SCE_S_ISREG(x.st_mode)||!SCE_S_ISREG(y.st_mode)||x.st_size!=y.st_size||x.st_size<64||x.st_size>4*1024*1024)return 0;
    int f=sceIoOpen(a,SCE_O_RDONLY,0),g=sceIoOpen(b,SCE_O_RDONLY,0),ok=f>=0&&g>=0;unsigned left=(unsigned)x.st_size;
    while(ok&&left){unsigned n=left>sizeof(rc_chunk)?sizeof(rc_chunk):left;int m=sceIoRead(f,rc_chunk,n),k=sceIoRead(g,rc_check,n);if(m!=(int)n||k!=(int)n||memcmp(rc_chunk,rc_check,n))ok=0;else left-=n;}
    if(f>=0&&sceIoClose(f)<0)ok=0;
    if(g>=0&&sceIoClose(g)<0)ok=0;
    return ok;
}
#ifdef VTC_RELEASE_PRE1
/* Existing pairing is never exported or replaced by an offline-only VPK.
 * The desktop's normal export path supplies both records and a personalized
 * plugin. First install may create the records; conflicts fail closed. */
static const char *const pair_src[]={"app0:payload/vitatranslate-network.bin","app0:payload/vitatranslate-admin.bin"};
#ifdef VTC_RELEASE_PRE2
static const char *const pair_dst[]={"ux0:data/vitatranslate-network.v11.bin","ux0:data/vitatranslate-admin.v11.bin"};
#else
static const char *const pair_dst[]={"ux0:data/vitatranslate-network.bin","ux0:data/vitatranslate-admin.bin"};
#endif
static int rc_pair_state(void){
    int a=stat_path(pair_src[0]),b=stat_path(pair_src[1]);
#ifdef VTC_RELEASE_PRE2
    if(a==ENOENT_VITA&&b==ENOENT_VITA){
        int da=stat_path(pair_dst[0]),db=stat_path(pair_dst[1]);
        int installed=0;
        if(da>=0&&db>=0){VtcNetworkConfig net,adm;if(vtc_network_load(pair_dst[0],&net)<0||vtc_network_load(pair_dst[1],&adm)<0||strcmp(net.host,adm.host)||memcmp(net.port,adm.port,2)||memcmp(net.point,adm.point,65))return -2;installed=2;}
        else if(da!=ENOENT_VITA||db!=ENOENT_VITA)installed=1;
#ifdef VTC_RELEASE_ID
        rc_variant=vt_install_versioned_variant(0,installed);
#else
        rc_variant=vt_install_variant(0,installed,stat_path(VTC_PLUGIN)>=0);
#endif
        if(rc_variant==VT_INSTALL_BLOCK)return -2;
        rc_dst[0]=rc_variant==VT_INSTALL_OFFLINE?VTC_PLUGIN_OFFLINE:VTC_PLUGIN;
        return 1;
    }
    rc_variant=VT_INSTALL_PAIRED;rc_dst[0]=VTC_PLUGIN;
#else
    if(a==ENOENT_VITA&&b==ENOENT_VITA)return stat_path(pair_dst[0])==ENOENT_VITA&&stat_path(pair_dst[1])==ENOENT_VITA?1:-2;
#endif
    if(a<0||b<0)return -1;
    VtcNetworkConfig net,adm;if(vtc_network_load(pair_src[0],&net)<0||vtc_network_load(pair_src[1],&adm)<0||strcmp(net.host,adm.host)||memcmp(net.port,adm.port,2)||memcmp(net.point,adm.point,65))return -1;
    int missing=0;for(unsigned i=0;i<2;i++){int k=stat_path(pair_dst[i]);if(k==ENOENT_VITA)missing=1;else if(k<0||!rc_equal(pair_src[i],pair_dst[i]))return -2;}
    return missing?0:1;
}
static int rc_deploy_pair(void){int state=rc_pair_state();if(state<0)return 0;if(state==1)return 1;for(unsigned i=0;i<2;i++){if(rc_equal(pair_src[i],pair_dst[i]))continue;VtcNetworkConfig p;if(stat_path(pair_dst[i])!=ENOENT_VITA||vtc_network_load(pair_src[i],&p)<0||write_file(pair_dst[i],&p,sizeof(p))<0||!rc_equal(pair_src[i],pair_dst[i]))return 0;}return rc_pair_state()==1;}
#endif
static int rc_payload_state(void){
    int missing=0;
#ifdef VTC_RELEASE_PRE1
    int pair=rc_pair_state();if(pair<0)return pair;if(!pair)missing=1;
#endif
    for(unsigned i=0;i<2;i++){
        const char *src=rc_source(i);
        SceIoStat s;if(sceIoGetstat(src,&s)<0||!SCE_S_ISREG(s.st_mode)||s.st_size<64||s.st_size>4*1024*1024)return -1;
        char tmp[128];snprintf(tmp,sizeof(tmp),"%s.vt-install-new",rc_dst[i]);
#ifdef VTC_RELEASE_ID
        SceIoStat staged;int st=sceIoGetstat(tmp,&staged);
        if(st!=ENOENT_VITA&&(st<0||!SCE_S_ISREG(staged.st_mode)))return -1;
#else
        if(stat_path(tmp)!=ENOENT_VITA)return -1;
#endif
        int k=stat_path(rc_dst[i]);if(k==ENOENT_VITA)missing=1;else if(k<0||!rc_equal(src,rc_dst[i]))return -1;
    }
    int r=vou_rule_builtin_status(VOU_ROOT);if(r<0)return -1;if(!r)missing=1;
    return missing?0:1;
}
static int rc_deploy(void){
    if(rc_payload_state()<0)return 0;
#ifdef VTC_RELEASE_PRE1
    if(!rc_deploy_pair())return 0;
#endif
    for(unsigned i=0;i<2;i++){
        const char *src=rc_source(i);
        if(rc_equal(src,rc_dst[i]))continue;
        char tmp[128];snprintf(tmp,sizeof(tmp),"%s.vt-install-new",rc_dst[i]);if(stat_path(rc_dst[i])!=ENOENT_VITA)return 0;
#ifdef VTC_RELEASE_ID
        /* A previous attempt may have stopped while copying this release's
         * own staging file. Reuse a verified copy, or discard only this
         * incomplete staging file. Never remove an installed binary. */
        SceIoStat staged;int st=sceIoGetstat(tmp,&staged);
        if(st!=ENOENT_VITA){
            if(st<0||!SCE_S_ISREG(staged.st_mode))return 0;
            if(rc_equal(src,tmp)){
                if(stat_path(rc_dst[i])!=ENOENT_VITA||sceIoRename(tmp,rc_dst[i])<0||!rc_equal(src,rc_dst[i]))return 0;
                continue;
            }
            if(sceIoRemove(tmp)<0||stat_path(tmp)!=ENOENT_VITA)return 0;
        }
#else
        if(stat_path(tmp)!=ENOENT_VITA)return 0;
#endif
        int f=sceIoOpen(src,SCE_O_RDONLY,0);if(f<0)return 0;
        int g=sceIoOpen(tmp,SCE_O_WRONLY|SCE_O_CREAT,0666);if(g<0){sceIoClose(f);return 0;}
        int ok=1;unsigned total=0;for(;;){int n=sceIoRead(f,rc_chunk,sizeof(rc_chunk));if(n<0){ok=0;break;}if(!n)break;if(!total&&(n<4||memcmp(rc_chunk,"SCE\0",4))){ok=0;break;}total+=(unsigned)n;if(total>4*1024*1024){ok=0;break;}unsigned off=0;while(off<(unsigned)n){int k=sceIoWrite(g,rc_chunk+off,(unsigned)n-off);if(k<=0){ok=0;break;}off+=(unsigned)k;}if(!ok)break;}
        if(sceIoSyncByFd(g,0)<0)ok=0;
        if(sceIoClose(g)<0)ok=0;
        if(sceIoClose(f)<0)ok=0;
        if(!ok||!rc_equal(src,tmp)||stat_path(rc_dst[i])!=ENOENT_VITA||sceIoRename(tmp,rc_dst[i])<0||!rc_equal(src,rc_dst[i]))return 0;
    }
    return vou_rule_install_builtin(VOU_ROOT,"app0:hooks/profiles.vjhp")&&rc_payload_state()==1;
}
static int rc_render(size_t *n,int *boot){size_t m=0;if(config_render_for(original,original_len,games,count,rc_plan,sizeof(rc_plan),&m,rc_dst[0])<0)return -1;return rc_kernel_render(rc_plan,m,output,sizeof(output),n,boot);}
#ifdef VTB_RELEASE_DIGEST
/* A manager reopen is not proof of a reboot. Require the matching running
 * broker and both config files before removing any superseded payload. */
static int rc_running_release(void){
    static VtbReply reply;
    static const char expected[]=VTB_RELEASE_DIGEST;
    VtbRequest q={VTB_ABI,VTB_RELEASE_STATUS,0,0,0};
    if(!VJO_IMPORT_READY(vtoBrokerCall))return 0;
    memset(&reply,0,sizeof(reply));
    return vtoBrokerCall(&q,&reply)==0&&reply.abi==VTB_ABI&&reply.status==0&&
        reply.length==VTB_RELEASE_DIGEST_BYTES&&sizeof(expected)==VTB_RELEASE_DIGEST_BYTES+1&&
        !memcmp(reply.data,expected,VTB_RELEASE_DIGEST_BYTES);
}
static int rc_cleanup_config(const char *path,int kind,int active,char *buf,size_t *n){
    *n=0;if(!vt_cleanup_config_kind_ok(kind,active))return 0;
    if(kind==0)return 1;
    return read_file(path,buf,VTC_CONFIG_MAX,n)==0&&!memchr(buf,0,*n);
}
static int rc_cleanup_snapshot(size_t *an,size_t *bn){
    int ux=config_kind("ux0:tai/config.txt"),ur=config_kind("ur0:tai/config.txt");
    int active_ux=!strcmp(config,"ux0:tai/config.txt");
    if(leftover("ux0:tai/config.txt")||leftover("ur0:tai/config.txt")||
       !vt_cleanup_active_ok(ux,ur,active_ux)||
       !rc_cleanup_config("ux0:tai/config.txt",ux,active_ux,rc_plan,an)||
       !rc_cleanup_config("ur0:tai/config.txt",ur,!active_ux,verify,bn))return 0;
    const char *active=active_ux?rc_plan:verify;
    size_t active_n=active_ux?*an:*bn;
    return active_n==original_len&&!memcmp(active,original,active_n);
}
static void rc_cleanup_old(void){
    if(reboot_needed||setup_pending)return;
    if(!rc_running_release()){
        snprintf(io_detail,sizeof(io_detail),"舊檔清理：等待核心確認");return;
    }
    size_t an=0,bn=0;
    if(!rc_cleanup_snapshot(&an,&bn)){
        snprintf(io_detail,sizeof(io_detail),"舊檔清理：設定未確認");return;
    }
    const char *roots[]={"ux0:data","ur0:tai"};
    /* Never mutate a directory while iterating it. Bound memory and work;
     * a later refresh may safely collect the next batch if necessary. */
    static char paths[128][128];
    unsigned removed=0,failed=0,more=0;
    for(unsigned r=0;r<2;r++){
        SceUID d=sceIoDopen(roots[r]);if(d<0){failed++;continue;}
        SceIoDirent e;unsigned count=0;int rc;
        while(memset(&e,0,sizeof(e)),(rc=sceIoDread(d,&e))>0){
            char path[128];
            int len=snprintf(path,sizeof(path),"%s/%s",roots[r],e.d_name);
            if(len<0||(size_t)len>=sizeof(path)||!vt_cleanup_owned(path))continue;
            if(!vt_cleanup_eligible(path,rc_plan,an,verify,bn,1))continue;
            if(count>=sizeof(paths)/sizeof(*paths)){more=1;break;}
            memcpy(paths[count++],path,(size_t)len+1);
        }
        int closed=sceIoDclose(d);
        if(rc<0||closed<0){failed++;continue;}
        for(unsigned i=0;i<count;i++){
            const char *path=paths[i];
            /* Re-read both configs before each deletion, including priority
             * changes; fail closed if either config cannot be classified. */
            if(!rc_cleanup_snapshot(&an,&bn)){
                snprintf(io_detail,sizeof(io_detail),"已清理%u，設定變更",removed);return;
            }
            if(!vt_cleanup_eligible(path,rc_plan,an,verify,bn,1))continue;
            SceIoStat st;int sr=sceIoGetstat(path,&st);
            if(sr==ENOENT_VITA)continue;
            if(sr<0||!SCE_S_ISREG(st.st_mode)){failed++;continue;}
            char magic[4];int fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0){failed++;continue;}
            int n=sceIoRead(fd,magic,sizeof(magic));int closed=sceIoClose(fd);
            if(n!=4||closed<0||memcmp(magic,"SCE\0",4)){failed++;continue;}
            if(sceIoRemove(path)>=0&&stat_path(path)==ENOENT_VITA)removed++;else failed++;
        }
    }
    if(failed||more)snprintf(io_detail,sizeof(io_detail),"清理%u，待重掃%u%s",removed,failed,more?"+":"");
    else snprintf(io_detail,sizeof(io_detail),"舊檔清理：%u 檔",removed);
}
#endif
#endif
#if defined(PSV_DESKTOP) && !defined(VTC_INTEGRATED_PREVIEW)
/* Personalized VPK payload. Stage and verify every changed file before replacing
 * any destination. Keep old files as timestamped backups; never edit taiHEN here. */
static int deploy_payload(void){
    static const char *src[]={"app0:payload/psv_translate_capture_v08.suprx","app0:payload/vitatranslate-network.bin","app0:payload/vitatranslate-admin.bin"};
    static const char *dst[]={VTC_PLUGIN,"ux0:data/vitatranslate-network.bin","ux0:data/vitatranslate-admin.bin"};
    int present=0;
    for(int i=0;i<3;i++){int r=stat_path(src[i]);if(r>=0)present++;else if(r!=ENOENT_VITA){io_error("payload stat",r);return -1;}}
    if(!present)return 0; /* Legacy generic VPK still works with manually installed files. */
    if(present!=3){io_error("payload incomplete",-1);return -1;}
    VtcNetworkConfig net,adm;
    if(vtc_network_load(src[1],&net)<0||vtc_network_load(src[2],&adm)<0||strcmp(net.host,adm.host)||memcmp(net.port,adm.port,2)||memcmp(net.point,adm.point,65)){
        io_error("payload pairing",-1);return -1;
    }
    enum {MAX=1024*1024};
    unsigned char *data=malloc(MAX),*check=malloc(MAX);
    if(!data||!check){free(data);free(check);io_error("payload memory",-1);return -1;}
    char tmp[3][128],bak[3][128];int staged[3]={0},old[3]={0},moved[3]={0},installed[3]={0};
    unsigned long long stamp=(unsigned long long)sceKernelGetSystemTimeWide();int rc=-1;
    for(int i=0;i<3;i++){
        snprintf(tmp[i],sizeof(tmp[i]),"%s.vt-install-new",dst[i]);
        snprintf(bak[i],sizeof(bak[i]),"%s.vt-%016llx.bak",dst[i],stamp);
        if(stat_path(tmp[i])!=ENOENT_VITA||stat_path(bak[i])!=ENOENT_VITA){io_error("payload pending",-1);goto fail;}
        size_t n=0,m=0;
        if(read_file(src[i],data,MAX,&n)<0||(i==0&&(n<64||memcmp(data,"SCE\0",4)))||(i!=0&&n!=sizeof(VtcNetworkConfig))){io_error("payload read",-1);goto fail;}
        int kind=config_kind(dst[i]);if(kind<0||(kind==0&&stat_path(dst[i])!=ENOENT_VITA)){io_error("payload destination",-1);goto fail;}
        old[i]=kind==1;
        if(old[i]){
            if(read_file(dst[i],check,MAX,&m)<0){io_error("payload existing read",-1);goto fail;}
            if(m==n&&!memcmp(data,check,n))continue;
        }
        staged[i]=1;
        if(write_file(tmp[i],data,n)<0||read_file(tmp[i],check,MAX,&m)<0||m!=n||memcmp(data,check,n)){io_error("payload stage",-1);goto fail;}
    }
    for(int i=0;i<3;i++)if(staged[i]){
        if(old[i]){int r=sceIoRename(dst[i],bak[i]);if(r<0){io_error("payload backup",r);goto fail;}moved[i]=1;}
        int r=sceIoRename(tmp[i],dst[i]);if(r<0){io_error("payload install",r);goto fail;}
        installed[i]=1;staged[i]=0;
        size_t n=0,m=0;
        if(read_file(src[i],data,MAX,&n)<0||read_file(dst[i],check,MAX,&m)<0||n!=m||memcmp(data,check,n)){io_error("payload verify",-1);goto fail;}
    }
    rc=0;goto done;
fail:
    for(int i=2;i>=0;i--){
        if(installed[i]&&sceIoRemove(dst[i])<0){io_error("payload rollback",-1);continue;}
        if(moved[i]&&sceIoRename(bak[i],dst[i])<0)io_error("payload restore",-1);
        if(staged[i])sceIoRemove(tmp[i]);
    }
done:
    free(data);free(check);return rc;
}
#endif
static void refresh(void){
    can_write=dirty=confirm=0;config=0;io_detail[0]=0;scan();
#if defined(PSV_DESKTOP) && !defined(VTC_INTEGRATED_PREVIEW)
    if(deploy_payload()<0){status=&ml_st_payload;return;}
#endif
    if(leftover("ux0:tai/config.txt")||leftover("ur0:tai/config.txt")){
        status=&ml_st_interrupted;return;
    }
    int kind=config_kind("ux0:tai/config.txt");
    if(kind==1)config="ux0:tai/config.txt";
    else if(kind==0&&config_kind("ur0:tai/config.txt")==1)config="ur0:tai/config.txt";
    if(!config||read_file(config,original,sizeof(original),&original_len)<0){status=&ml_st_unavailable;return;}
    if(config_scan(original,original_len,games,count)<0){status=&ml_st_unsupported;return;}
#ifdef VTC_RELEASE_RC
    /* First launch offers one explicit setup confirmation. No live module
     * loading; core is installed under ur0 so it is available at boot. */
    size_t n=0;int boot=0,p=rc_payload_state();
    if(p<0){
#ifdef VTC_RELEASE_PRE1
        status=p==-2?&ml_rc_pair_required:&ml_st_payload;
#else
        status=&ml_st_payload;
#endif
        return;}
    if(rc_render(&n,&boot)<0){status=&ml_st_unsupported;return;}
    setup_pending=!p||n!=original_len||memcmp(output,original,n);can_write=1;dirty=setup_pending;
    status=reboot_needed?&ml_rc_restart:setup_pending?&ml_rc_setup:&ml_st_ready;
    if(setup_pending&&!reboot_needed)confirm=1;
#ifdef VTB_RELEASE_DIGEST
    if(!setup_pending&&!reboot_needed)rc_cleanup_old();
#endif
    return;
#endif
#if defined(VTC_INTEGRATED_PREVIEW) && !defined(VTC_TRIAL_CONFIG_EDIT)
    status=&ml_st_preview;return;
#endif
    if(config_kind(VTC_PLUGIN)!=1){status=&ml_st_missing;return;}
#ifdef VTC_TRIAL_CONFIG_EDIT
    for(unsigned i=0;i<count;i++)baseline_enabled[i]=(unsigned char)!!games[i].enabled;
#endif
    can_write=1;status=&ml_st_ready;
}
static int match_file(const char *p,const void *expected,size_t n){
    size_t len=0;return read_file(p,verify,sizeof(verify),&len)==0&&len==n&&!memcmp(verify,expected,n);
}
static void apply(void){
    confirm=0;if(!can_write||!dirty)return;io_detail[0]=0;
    if(leftover(config)||!match_file(config,original,original_len)||
       (!strcmp(config,"ur0:tai/config.txt")&&config_kind("ux0:tai/config.txt")!=0)){
        can_write=0;status=&ml_st_changed;return;
    }
    size_t n=0;
#ifdef VTC_RELEASE_RC
    int boot=0;if(rc_payload_state()<0||rc_render(&n,&boot)<0){status=&ml_st_render;return;}
    int first_setup=setup_pending;
    if(!rc_deploy()){can_write=0;status=&ml_st_payload;return;}
    if(!match_file(config,original,original_len)){can_write=0;status=&ml_st_changed;return;}
#elif defined(VTC_TRIAL_CONFIG_EDIT)
    if(config_render_changed(original,original_len,games,baseline_enabled,count,output,sizeof(output),&n)<0){status=&ml_st_render;return;}
#else
    if(config_render(original,original_len,games,count,output,sizeof(output),&n)<0){status=&ml_st_render;return;}
#endif
    if(n==original_len&&!memcmp(output,original,n)){dirty=0;
#ifdef VTC_RELEASE_RC
        setup_pending=0;if(first_setup)reboot_needed=1;status=reboot_needed?&ml_rc_restart:&ml_st_same;
#else
        status=&ml_st_same;
#endif
        return;}
    char tmp[128],old[128],bak[128];snprintf(tmp,sizeof(tmp),"%s.vt-new",config);snprintf(old,sizeof(old),"%s.vt-old",config);
    snprintf(bak,sizeof(bak),"%s.vt-%016llx.bak",config,(unsigned long long)sceKernelGetSystemTimeWide());
    int rc=stat_path(bak);
    if(rc!=ENOENT_VITA){io_error("backup stat",rc);can_write=0;status=&ml_st_failed;return;}
    if(write_file(tmp,output,n)<0){can_write=0;status=&ml_st_failed;return;}
    if(!match_file(tmp,output,n)||!match_file(config,original,original_len)){io_error("verify",-1);can_write=0;status=&ml_st_failed;return;}
    rc=sceIoRename(config,old);
    if(rc<0){io_error("rename old",rc);can_write=0;status=&ml_st_failed;return;}
    rc=sceIoRename(tmp,config);
    if(rc<0){io_error("rename new",rc);
        int restored=sceIoRename(old,config);
        can_write=0;status=restored>=0?&ml_st_failed:&ml_st_recovery;return;
    }
    if(!match_file(config,output,n)){
        int saved=sceIoRename(config,tmp);int restored=saved>=0?sceIoRename(old,config):-1;
        can_write=0;status=restored>=0?&ml_st_failed:&ml_st_recovery;return;
    }
    rc=sceIoRename(old,bak);if(rc<0){io_error("rename backup",rc);can_write=0;status=&ml_st_recovery;return;}
    memcpy(original,output,n);original_len=n;dirty=0;
#ifdef VTC_RELEASE_RC
    setup_pending=0;if(boot||first_setup)reboot_needed=1;
    if(reboot_needed){status=&ml_rc_restart;return;}
#endif
#ifdef VTC_TRIAL_CONFIG_EDIT
    for(unsigned i=0;i<count;i++)baseline_enabled[i]=(unsigned char)!!games[i].enabled;
#endif
    rc=taiReloadConfig();
    if(rc<0){io_error("taiHEN reload",rc);status=&ml_st_reload_failed;return;}
    status=&ml_st_saved;
}
static void choose(unsigned i){if(can_write&&i<count){games[i].enabled=!games[i].enabled;dirty=1;status=&ml_st_pending;}}
static void select_row(int i){
    if(!count)return;
    if(i<0)i=0;
    if((unsigned)i>=count)i=(int)count-1;
    selected=(unsigned)i;if(selected<first)first=selected;if(selected>=first+ROWS)first=selected-ROWS+1;
}
static void quota_text(char *out,size_t n,unsigned remain,unsigned limit){
    if(remain==0xffffffffu||limit==0xffffffffu)snprintf(out,n,"-- / --");
    else snprintf(out,n,"%u / %u",remain,limit);
}
static void draw_api(void){
    box(0,0,W,H,0xff201710);box(0,0,W,84,0xff37291b);
    bitmap(28,20,api_page==1?ml_api_title:ml_pool_title,0xffffffff);
    box(24,440,170,48,0xff554235);center(24,440,170,48,ml_return,0xffffffff);
    if(api_page==1){
        char s[120];bitmap(32,100,ml_quota,0xffe4d6be);
        box(24,142,912,52,0xff332a22);
        box(24,204,912,52,0xff332a22);
        bitmap(42,156,ml_daily,0xffe4d6be);quota_text(s,sizeof(s),quota.v[0],quota.v[1]);txt(570,158,340,api_valid?s:"-- / --",0xffffffff);
        bitmap(42,218,ml_tokens,0xffe4d6be);quota_text(s,sizeof(s),quota.v[2],quota.v[3]);txt(570,220,340,api_valid?s:"-- / --",0xffffffff);
        if(api_valid){
            bitmap(32,274,ml_api_key,0xffe4d6be);
            bitmap(220,274,ml_tail,0xffe4d6be);txt(280,274,350,quota.suffix,0xffe4d6be);
            if(quota.v[4]!=0xffffffffu){
                bitmap(32,309,ml_api_last,0xffe4d6be);
                snprintf(s,sizeof(s),"%u s",quota.v[4]);txt(190,309,250,s,0xffe4d6be);
                bitmap(470,309,ml_api_http,0xffe4d6be);snprintf(s,sizeof(s),"HTTP %u",quota.v[5]);txt(620,309,260,s,0xffe4d6be);
            }else bitmap(32,309,ml_api_unknown,0xffe4d6be);
            if(quota.v[6]!=0xffffffffu){bitmap(32,340,ml_api_retry,0xffe4d6be);snprintf(s,sizeof(s),"%u s",quota.v[6]);txt(270,340,400,s,0xffe4d6be);}
        }
        bitmap(32,374,ml_output_limit,0xffe4d6be);
        bitmap(32,405,ml_shared,0xffe4d6be);
        box(248,440,235,48,0xff554235);center(248,440,235,48,ml_refresh,0xffffffff);
        box(685,440,250,48,0xff946b2d);center(685,440,250,48,ml_edit,0xffffffff);
    }else if(api_page==3){
        bitmap(28,88,ml_pool_manual,0xffe4d6be);
        bitmap(560,88,ml_pool_pc,0xffe4d6be);
        for(unsigned i=0;i<(api_valid?quota.count:0);i++){
            int y=120+(int)i*38;char s[32];
            box(24,y,912,34,i==pool_selected?0xff554235:0xff332a22);
            snprintf(s,sizeof(s),"Key %u",i+1);txt(42,y+6,180,s,0xfff7f7f7);
            bitmap(230,y+6,ml_tail,0xffe4d6be);txt(292,y+6,150,quota.keys[i],0xfff7f7f7);
            center(810,y,100,34,i==0?ml_pool_current:ml_pool_stored,i==0?0xff8ee58e:0xffd9cbb0);
        }
        box(210,440,230,48,0xff554235);center(210,440,230,48,ml_pool_use,0xffffffff);
        box(450,440,180,48,0xff554235);center(450,440,180,48,ml_pool_delete,0xffffffff);
        box(685,440,250,48,0xff554235);center(685,440,250,48,ml_refresh,0xffffffff);
        if(api_confirm==2){
            box(128,134,704,270,0xff30231c);bitmap(160,152,ml_pool_delete_ask,0xffffffff);
            box(160,324,260,54,0xff66574a);center(160,324,260,54,ml_cancel,0xffffffff);
            box(540,324,260,54,0xff946b2d);center(540,324,260,54,ml_confirm,0xffffffff);
        }
    }
    bitmap(24,504,*(api_busy?&ml_api_busy:api_message),0xffe4d6be);
}
static void api_tap(int x,int y){
    if(api_busy)return;
    if(api_confirm){if(y>=324&&y<378){if(x>=540&&x<800)accept_delete();else if(x>=160&&x<420)api_confirm=0;}return;}
    if(y>=440&&y<488&&x>=24&&x<194){if(api_page==3)api_page=1;else api_page=0;return;}
    if(api_page==1){
        if(y>=440&&y<488&&x>=248&&x<483){admin_action=1;api_busy=1;}
        else if(y>=440&&y<488&&x>=685)enter_pool();
    }else if(api_page==3){
        if(y>=120&&y<424&&x>=24&&x<936&&api_valid){unsigned i=(unsigned)(y-120)/38;if(i<quota.count)pool_selected=i;}
        else if(y>=440&&y<488){if(x>=210&&x<440)pool_use();else if(x>=450&&x<630)pool_delete();else if(x>=685){admin_action=1;api_busy=1;}}
    }
}
static void api_pad(unsigned press){
    if(api_busy)return;
    if(api_confirm){if(press&back_button)api_confirm=0;else if(press&confirm_button)accept_delete();return;}
    if(press&back_button){if(api_page==3)api_page=1;else api_page=0;return;}
    if(api_page==1){if(press&confirm_button)enter_pool();if(press&SCE_CTRL_TRIANGLE){admin_action=1;api_busy=1;}return;}
    if(api_page==3){
        if((press&SCE_CTRL_UP)&&pool_selected>0)pool_selected--;
        if((press&SCE_CTRL_DOWN)&&pool_selected+1<quota.count)pool_selected++;
        if(press&confirm_button)pool_use();
        if(press&SCE_CTRL_SQUARE)pool_delete();
        if(press&SCE_CTRL_TRIANGLE){admin_action=1;api_busy=1;}
        return;
    }
}
static void draw(void){
#ifdef VOU_INTEGRATED
    if(vou_view_active()){vou_view_draw(fb);return;}
#endif
    if(api_page){draw_api();return;}
    box(0,0,W,H,0xff201710);box(0,0,W,86,0xff37291b);
    bitmap(30,10,ml_heading,0xfff7f7f7);
    bitmap(30,50,ml_subheading,0xffcbbca8);
    unsigned enabled=0;for(unsigned i=0;i<count;i++)enabled+=!!games[i].enabled;
    char line[100];snprintf(line,sizeof(line),"%u / %u%s",enabled,count,truncated?"+":"");
    bitmap(30,94,ml_enabled_count,0xffd9cbb0);
    txt(260,92,160,line,0xffd9cbb0);
    txt(440,92,490,config?config:"--",0xffd9cbb0);
    if(!count)bitmap(30,168,ml_no_games,0xffe4d6be);
    for(unsigned r=0;r<ROWS&&first+r<count;r++){
        unsigned i=first+r;int y=128+(int)r*60;
        box(24,y,912,56,i==selected?0xff554235:0xff332a22);
        txt(42,y+4,740,names[i],0xfff7f7f7);
        txt(42,y+30,650,games[i].id,0xffb4aa98);
        box(822,y+10,90,36,can_write?(games[i].enabled?0xff467d29:0xff5c4d40):0xff51483e);
        if(can_write)center(822,y+10,90,36,games[i].enabled?ml_on:ml_off,0xffffffff);
#ifdef VTC_INTEGRATED_PREVIEW
        else if(status==&ml_st_preview)center(822,y+10,90,36,games[i].enabled?ml_on:ml_off,0xffffffff);
#endif
        else txt(852,y+18,50,"--",0xffffffff);
    }
    box(24,436,210,52,0xff554235);center(24,436,210,52,ml_rescan,0xffffffff);
    box(252,436,100,52,0xff554235);center(252,436,100,52,ml_prev,0xffffffff);
    box(362,436,100,52,0xff554235);center(362,436,100,52,ml_next,0xffffffff);
    box(480,436,210,52,0xff554235);center(480,436,210,52,ml_api,0xffffffff);
    box(706,436,230,52,can_write&&dirty?0xffae7430:0xff51483e);center(706,436,230,52,ml_apply,0xffffffff);
    bitmap(24,504,*status,0xffe4d6be);
    if(io_detail[0])txt(550,504,390,io_detail,0xffe4d6be);
    if(confirm){
        box(128,134,704,270,0xff30231c);
#ifdef VTC_RELEASE_RC
        bitmap(160,152,setup_pending?ml_rc_ask:ml_ask,0xffffffff);
        bitmap(160,208,setup_pending?ml_rc_explain:ml_explain,0xffe4d6be);
        bitmap(160,246,setup_pending?ml_rc_backup:ml_backup,0xffe4d6be);
#else
        bitmap(160,152,ml_ask,0xffffffff);
        bitmap(160,208,ml_explain,0xffe4d6be);
        bitmap(160,246,ml_backup,0xffe4d6be);
#endif
        box(160,324,260,54,0xff66574a);center(160,324,260,54,ml_cancel,0xffffffff);
        box(540,324,260,54,0xff946b2d);center(540,324,260,54,ml_confirm,0xffffffff);
    }
}
static void tap(int x,int y){
#ifdef VOU_INTEGRATED
    if(vou_view_active()){vou_view_tap(x,y);return;}
#endif
    if(api_page){api_tap(x,y);return;}
    if(confirm){if(y>=324&&y<378){if(x>=540&&x<800)apply();else if(x>=160&&x<420)confirm=0;}return;}
    if(y>=128&&y<428){unsigned i=first+(unsigned)(y-128)/60;if(i<count){
#ifdef VOU_INTEGRATED
        unsigned action=vt_nav_row(x,y);if(action==VT_NAV_NONE)return;select_row((int)i);
        if(action==VT_NAV_GAME)vou_view_open(games[i].id,names[i],font,confirm_button,back_button);else choose(i);
#else
        select_row((int)i);choose(i);
#endif
    }return;}
    if(y>=436&&y<488){
        if(x>=24&&x<234){if(dirty&&can_write)status=&ml_st_pending;else refresh();}
        else if(x>=252&&x<462)select_row((int)selected+(x<357?-ROWS:ROWS));
        else if(x>=480&&x<690)enter_api();
        else if(x>=706&&x<936&&dirty&&can_write)confirm=1;
    }
}
int main(void){
    SceUID mem=sceKernelAllocMemBlock("vtManagerFB",SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,4*1024*1024,0);
    if(mem<0||sceKernelGetMemBlockBase(mem,(void**)&fb)<0)return 1;
    init_font();if(!font){sceKernelFreeMemBlock(mem);return 2;}
    init_buttons();refresh();sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START);
    unsigned old=0;int was_touch=0,tx=0,ty=0,done=0,redraw=1;
    uint32_t *buffers=fb;unsigned frame=0;
    while(!done){
        SceCtrlData pad={0};sceCtrlPeekBufferPositive(0,&pad,1);unsigned press=pad.buttons&~old;old=pad.buttons;
#ifdef VOU_INTEGRATED
        if(vou_view_active())vou_view_pad(press);
        else
#endif
        if(api_page)api_pad(press);
        else if(confirm){if(press&back_button)confirm=0;else if(press&confirm_button)apply();}
        else{
            if(press&SCE_CTRL_UP)select_row((int)selected-1);
            if(press&SCE_CTRL_DOWN)select_row((int)selected+1);
            if(press&SCE_CTRL_L1)select_row((int)selected-ROWS);
            if(press&SCE_CTRL_R1)select_row((int)selected+ROWS);
#ifdef VOU_INTEGRATED
            if((press&confirm_button)&&!(press&back_button)&&selected<count)vou_view_open(games[selected].id,names[selected],font,confirm_button,back_button);
            if(press&SCE_CTRL_SQUARE)choose(selected);
#else
            if((press&confirm_button)&&!(press&back_button))choose(selected);
#endif
            if(press&SCE_CTRL_TRIANGLE)enter_api();
            if(press&SCE_CTRL_START&&dirty&&can_write)confirm=1;
            if(press&back_button)done=1;
        }
        SceTouchData d={0};int touch=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&d,1)>0&&d.reportNum>0;
        if(touch){tx=d.report[0].x/2;ty=d.report[0].y/2;}
        if(was_touch&&!touch){tap(tx,ty);redraw=1;}
        was_touch=touch;
        if(press)redraw=1;
#ifdef VOU_INTEGRATED
        if(vou_view_active()&&vou_view_tick())redraw=1;
#endif
        if(redraw){
            fb=buffers+frame*W*H;draw();SceDisplayFrameBuf f={sizeof(f),fb,PITCH,0,W,H};
            if(sceDisplaySetFrameBuf(&f,SCE_DISPLAY_SETBUF_NEXTFRAME)<0)break;
            sceDisplayWaitVblankStart();frame^=1;redraw=0;
        }
        if(admin_action){
            int action=admin_action;
            int rc=admin_request((unsigned)action,0,pool_selected,&quota);
            admin_action=api_busy=0;api_valid=rc==0;
            api_message=rc<0?&ml_api_fail:action==3?&ml_pool_changed:action==4?&ml_pool_deleted:&ml_api_idle;
            if(rc==0)pool_selected=0;
            redraw=1;
        }
        sceKernelDelayThread(25000);
    }
    if(font)sceFontClose(font);
    if(fontlib)sceFontDoneLib(fontlib);
    admin_shutdown();
    sceKernelExitProcess(0);return 0;
}
