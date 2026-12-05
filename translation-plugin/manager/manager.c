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
#include "offline_ui.h"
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
static char names[VTC_TITLE_MAX][128];
static char original[VTC_CONFIG_MAX],output[VTC_CONFIG_MAX],verify[VTC_CONFIG_MAX];
static unsigned count,selected,first;
static size_t original_len;
static int dirty,confirm,can_write,truncated;
static const char *config;
static const Label *status=&ml_st_ready;
static char io_detail[96];
static void io_error(const char *step,int rc){snprintf(io_detail,sizeof(io_detail),"%s: %08X",step,(unsigned)rc);}
static AdminStatus quota;
static int api_page,api_valid,api_confirm,api_busy,admin_action;
static unsigned pool_selected;
static const Label *api_message=&ml_api_idle;
static unsigned confirm_button=SCE_CTRL_CIRCLE,back_button=SCE_CTRL_CROSS;
typedef struct {char name[VOU_FILE_NAME];uint64_t bytes;unsigned kind;} OfflineFile;
static OfflineFile offline_files[VOU_FILE_MAX];
static VouState offline;
static unsigned offline_count;
static int offline_page,offline_scan_rc,offline_truncated;

static void scan_offline(void){
    vou_rescan(&offline);offline_count=0;offline_truncated=0;offline_scan_rc=0;
    SceUID d=sceIoDopen(VOU_IMPORT_DIR);
    if(d<0){offline_scan_rc=d;return;}
    SceIoDirent e;int r;
    for(;;){
        memset(&e,0,sizeof(e));r=sceIoDread(d,&e);if(r<=0)break;
        if(!SCE_S_ISREG(e.d_stat.st_mode)||!memchr(e.d_name,0,sizeof(e.d_name)))continue;
        unsigned kind=vou_file_kind(e.d_name);if(!kind){if(strlen(e.d_name)>=VOU_FILE_NAME)offline_truncated=1;continue;}
        if(offline_count==VOU_FILE_MAX){offline_truncated=1;continue;}
        OfflineFile *f=&offline_files[offline_count++];
        memcpy(f->name,e.d_name,strlen(e.d_name)+1);f->bytes=(uint64_t)e.d_stat.st_size;f->kind=kind;
    }
    sceIoDclose(d);offline_scan_rc=r<0?r:0;
    if(r<0){offline_count=0;return;}
    for(unsigned i=1;i<offline_count;i++)for(unsigned j=i;j&&strcmp(offline_files[j-1].name,offline_files[j].name)>0;j--){OfflineFile t=offline_files[j];offline_files[j]=offline_files[j-1];offline_files[j-1]=t;}
}
static void enter_offline(void){offline_page=1;vou_page(&offline,VOU_HOME);if(!offline_count)scan_offline();}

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

static void enter_api(void){
#ifdef VTC_OFFLINE_UI_PREVIEW
    return; /* preview never requests a desktop connection */
#else
    api_page=1;api_confirm=0;api_valid=0;admin_action=1;api_busy=1;
#endif
}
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
#ifdef PSV_DESKTOP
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
    offline.game=VOU_NONE;offline.gcursor=offline.gfirst=0;
#ifdef VTC_OFFLINE_UI_PREVIEW
    status=&ml_of_exit_preview;return;
#endif
#ifdef PSV_DESKTOP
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
    if(config_kind(VTC_PLUGIN)!=1){status=&ml_st_missing;return;}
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
    if(config_render(original,original_len,games,count,output,sizeof(output),&n)<0){status=&ml_st_render;return;}
    if(n==original_len&&!memcmp(output,original,n)){dirty=0;status=&ml_st_same;return;}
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
static void offline_button(int x,int w,Label label,int active){
    box(x,440,w,48,active?0xff695132:0xff39332b);center(x,440,w,48,label,active?0xffffffff:0xff968a7c);
}
static void offline_file_size(char *s,size_t cap,uint64_t n){
    unsigned long long kib=(unsigned long long)(n/1024u);
    if(kib>=1024)snprintf(s,cap,"%llu.%02llu MiB",kib/1024,(kib%1024)*100/1024);
    else snprintf(s,cap,"%llu KiB",kib);
}
static void draw_offline(void){
    const uint32_t white=0xfff7f7f7,muted=0xffd9cbb0,accent=0xff9cd4ec;
    box(0,0,W,H,0xff201710);box(0,0,W,76,0xff37291b);
    bitmap(24,10,ml_of_heading,white);bitmap(24,49,ml_of_preview,muted);
    Label tabs[]={ml_of_home,ml_of_games,ml_of_packs,ml_of_subtitle};
    for(unsigned i=0;i<VOU_PAGE_COUNT;i++){
        int x=24+(int)i*228;box(x,80,220,44,i==offline.page?0xff695132:0xff332a22);
        center(x,80,220,44,tabs[i],i==offline.page?white:muted);
        if(i==offline.page)box(x,120,220,4,accent);
    }
    const Label *note=&ml_of_bind_wait;
    Label action=ml_of_choose,prev=ml_prev,next=ml_next;
    int page_buttons=0,scan_button=0,select_button=1;
    char line[100];
    if(offline.page==VOU_HOME){
        box(24,140,912,74,0xff332a22);bitmap(42,152,ml_of_game,muted);
        if(offline.game<count){txt(240,150,660,names[offline.game],white);txt(240,177,180,games[offline.game].id,muted);bitmap(450,177,!strcmp(games[offline.game].id,"PCSG01157")?ml_of_hook_ok:ml_of_hook_unknown,accent);}
        else bitmap(240,166,ml_of_none,muted);
        box(24,224,912,74,0xff332a22);bitmap(42,237,ml_of_pack,muted);
        if(offline.file<offline_count){OfflineFile *f=&offline_files[offline.file];txt(240,234,668,f->name,white);offline_file_size(line,sizeof(line),f->bytes);txt(240,262,240,line,muted);}
        else bitmap(240,251,ml_of_none,muted);
        box(24,308,912,72,0xff332a22);bitmap(42,320,ml_of_hook,white);bitmap(240,320,ml_of_ready,muted);bitmap(42,351,ml_of_home_note,muted);
        action=ml_of_go_games;
    }else if(offline.page==VOU_GAMES){
        bitmap(24,130,ml_of_game,muted);snprintf(line,sizeof(line),"%u",count);txt(842,129,90,line,muted);
        if(!count)bitmap(30,178,ml_no_games,muted);
        for(unsigned row=0;row<VOU_ROWS&&offline.gfirst+row<count;row++){
            unsigned i=offline.gfirst+row;int y=152+(int)row*58;
            box(24,y,912,54,i==offline.gcursor?0xff554235:0xff332a22);
            txt(42,y+3,650,names[i],white);txt(42,y+28,180,games[i].id,muted);
            bitmap(240,y+29,!strcmp(games[i].id,"PCSG01157")?ml_of_hook_ok:ml_of_hook_unknown,accent);
            if(i==offline.game)center(790,y+5,130,44,ml_of_selected,accent);
        }
        page_buttons=count>VOU_ROWS;select_button=count>0;
    }else if(offline.page==VOU_PACKS){
        bitmap(24,130,ml_of_source,muted);snprintf(line,sizeof(line),"%u%s",offline_count,offline_truncated?"+":"");txt(840,129,90,line,muted);
        if(!offline_count){
            bitmap(32,170,offline_scan_rc==ENOENT_VITA?ml_of_dir_missing:offline_scan_rc<0?ml_of_dir_error:ml_of_no_files,muted);
            txt(32,212,900,VOU_IMPORT_DIR,white);
            if(offline_scan_rc<0){snprintf(line,sizeof(line),"I/O %08X",(unsigned)offline_scan_rc);txt(32,246,800,line,muted);}
        }
        for(unsigned row=0;row<VOU_ROWS&&offline.ffirst+row<offline_count;row++){
            unsigned i=offline.ffirst+row;OfflineFile *f=&offline_files[i];int y=152+(int)row*58;
            box(24,y,912,54,i==offline.fcursor?0xff554235:0xff332a22);txt(42,y+3,690,f->name,white);
            offline_file_size(line,sizeof(line),f->bytes);txt(42,y+28,180,line,muted);txt(246,y+28,200,f->kind==VOU_JSON?"JSON":"SQLite",accent);
            if(i==offline.file)center(790,y+5,130,44,ml_of_selected,accent);
        }
        if(offline_truncated)bitmap(24,388,ml_of_scan_limit,muted);
        page_buttons=offline_count>VOU_ROWS;scan_button=1;select_button=offline_count>0;note=&ml_of_import_wait;
    }else{
        box(24,148,912,70,0xff332a22);bitmap(42,171,ml_of_trigger,muted);
        for(unsigned i=0;i<VOU_TRIGGER_COUNT;i++){
            Label l=i==VOU_AUTO?ml_of_auto:i==VOU_MANUAL?ml_of_manual:ml_of_pause;int x=394+(int)i*174;
            box(x,160,160,46,i==offline.trigger?0xff695132:0xff40352d);center(x,160,160,46,l,white);
        }
        box(24,228,912,60,0xff332a22);bitmap(42,246,ml_of_size,muted);snprintf(line,sizeof(line),"%u px",offline.font);txt(400,246,180,line,white);
        box(24,300,912,84,0xff101010);center(24,300,912,84,*ml_of_samples[(offline.font-16)/2],white);
        prev=ml_of_minus;next=ml_of_plus;action=ml_of_change;page_buttons=1;note=&ml_of_sub_wait;
    }
    bitmap(24,410,ml_of_nav,muted);
    offline_button(24,168,ml_return,1);offline_button(208,112,prev,page_buttons);offline_button(328,112,next,page_buttons);
    offline_button(456,216,ml_of_scan,scan_button);offline_button(688,248,action,select_button);
    bitmap(24,504,*note,muted);
}
static void offline_select(void){
    if(offline.page==VOU_HOME)vou_page(&offline,VOU_GAMES);
    else vou_select(&offline,count,offline_count);
}
static void offline_step(int delta){
    if(offline.page==VOU_SUBTITLE)vou_font(&offline,delta<0?-2:2);
    else vou_move(&offline,count,offline_count,delta*(int)VOU_ROWS);
}
static void offline_tap(int x,int y){
    int tab=vou_tab_at(x,y);if(tab>=0){vou_page(&offline,(unsigned)tab);return;}
    int row=vou_row_at(x,y);
    if(row>=0&&(offline.page==VOU_GAMES||offline.page==VOU_PACKS)){
        unsigned i=(offline.page==VOU_GAMES?offline.gfirst:offline.ffirst)+(unsigned)row;
        if(offline.page==VOU_GAMES&&i<count){offline.gcursor=i;offline_select();}
        else if(offline.page==VOU_PACKS&&i<offline_count){offline.fcursor=i;offline_select();}
        return;
    }
    if(offline.page==VOU_SUBTITLE&&y>=160&&y<206&&x>=394&&x<902){unsigned i=(unsigned)(x-394)/174;if(i<VOU_TRIGGER_COUNT&&(x-394)%174<160)offline.trigger=i;return;}
    switch(vou_footer_at(x,y)){
    case VOU_BACK:offline_page=0;break;
    case VOU_PREV:offline_step(-1);break;
    case VOU_NEXT:offline_step(1);break;
    case VOU_RESCAN:if(offline.page==VOU_PACKS)scan_offline();break;
    case VOU_SELECT:offline_select();break;
    default:break;
    }
}
static void offline_pad(unsigned press){
    if(press&back_button){offline_page=0;return;}
    if(press&SCE_CTRL_L1)vou_tab(&offline,-1);
    else if(press&SCE_CTRL_R1)vou_tab(&offline,1);
    else if(press&SCE_CTRL_UP)vou_move(&offline,count,offline_count,-1);
    else if(press&SCE_CTRL_DOWN)vou_move(&offline,count,offline_count,1);
    else if(press&SCE_CTRL_LEFT)offline_step(-1);
    else if(press&SCE_CTRL_RIGHT)offline_step(1);
    else if(press&SCE_CTRL_TRIANGLE){if(offline.page==VOU_PACKS)scan_offline();}
    else if(press&confirm_button)offline_select();
}
static void draw(void){
    if(offline_page){draw_offline();return;}
    if(api_page){draw_api();return;}
    box(0,0,W,H,0xff201710);box(0,0,W,86,0xff37291b);
    bitmap(30,10,ml_heading,0xfff7f7f7);
    bitmap(30,50,ml_subheading,0xffcbbca8);
    box(686,16,250,54,0xff695132);center(686,16,250,54,ml_offline,0xffffffff);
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
        bitmap(160,152,ml_ask,0xffffffff);
        bitmap(160,208,ml_explain,0xffe4d6be);
        bitmap(160,246,ml_backup,0xffe4d6be);
        box(160,324,260,54,0xff66574a);center(160,324,260,54,ml_cancel,0xffffffff);
        box(540,324,260,54,0xff946b2d);center(540,324,260,54,ml_confirm,0xffffffff);
    }
}
static void tap(int x,int y){
    if(offline_page){offline_tap(x,y);return;}
    if(api_page){api_tap(x,y);return;}
    if(confirm){if(y>=324&&y<378){if(x>=540&&x<800)apply();else if(x>=160&&x<420)confirm=0;}return;}
    if(x>=686&&x<936&&y>=16&&y<70){enter_offline();return;}
    if(y>=128&&y<428){unsigned i=first+(unsigned)(y-128)/60;if(i<count){select_row((int)i);choose(i);}return;}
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
    init_buttons();vou_init(&offline);refresh();
#ifdef VTC_OFFLINE_UI_PREVIEW
    enter_offline();
#endif
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START);
    unsigned old=0;int was_touch=0,tx=0,ty=0,done=0,redraw=1;
    uint32_t *buffers=fb;unsigned frame=0;
    while(!done){
        SceCtrlData pad={0};sceCtrlPeekBufferPositive(0,&pad,1);unsigned press=pad.buttons&~old;old=pad.buttons;
        if(offline_page)offline_pad(press);
        else if(api_page)api_pad(press);
        else if(confirm){if(press&back_button)confirm=0;else if(press&confirm_button)apply();}
        else{
            if(press&SCE_CTRL_UP)select_row((int)selected-1);
            if(press&SCE_CTRL_DOWN)select_row((int)selected+1);
            if(press&SCE_CTRL_L1)select_row((int)selected-ROWS);
            if(press&SCE_CTRL_R1)select_row((int)selected+ROWS);
            if((press&confirm_button)&&!(press&back_button))choose(selected);
            if(press&SCE_CTRL_TRIANGLE)enter_api();
            if(press&SCE_CTRL_SQUARE)enter_offline();
            if(press&SCE_CTRL_START&&dirty&&can_write)confirm=1;
            if(press&back_button)done=1;
        }
        SceTouchData d={0};int touch=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&d,1)>0&&d.reportNum>0;
        if(touch){tx=d.report[0].x/2;ty=d.report[0].y/2;}
        if(was_touch&&!touch){tap(tx,ty);redraw=1;}
        was_touch=touch;
        if(press)redraw=1;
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
