/* GPL-3.0. Independent Vita Translate Offline application. */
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
#ifdef VOU_INTEGRATED
#include "offline_labels.h"
#include "integrated_view.h"
#else
#include "manager_labels.h"
#endif
#include "offline_ui.h"
#include "import_job.h"
#include "catalog.h"
#include "../offline-db/fuzzy_policy.h"
#ifdef VOU_HOOK_CATALOG
#include "hook_catalog.h"
#include "rule_store.h"
#include "../offline-db/broker_core.h"
#endif
#define W 960
#define H 544
#define PITCH 960
#define VTC_TITLE_MAX 512
#define ENOENT_VITA ((int)0x80010002)
static uint32_t *fb;
#ifndef VOU_INTEGRATED
static SceFontLibHandle fontlib;
#endif
static SceFontHandle font;
typedef struct {char id[10];} VtcGame;
static VtcGame games[VTC_TITLE_MAX];
static char names[VTC_TITLE_MAX][128];
static unsigned count;
static int truncated,done;
static int vita_game_id(const char *s){
#ifdef VOU_HOOK_CATALOG
    return vtb_title_allowed(s);
#else
    if(strlen(s)!=9||memcmp(s,"PCS",3)||s[3]<'A'||s[3]>'Z')return 0;
    for(unsigned i=4;i<9;i++)if(s[i]<'0'||s[i]>'9')return 0;
    return 1;
#endif
}
#ifndef VOU_INTEGRATED
static int find_game(const VtcGame *g,unsigned count,const char *s,size_t n){
    if(n!=9)return -1;
    for(unsigned i=0;i<count;i++)if(!memcmp(g[i].id,s,9))return (int)i;
    return -1;
}
#endif
static unsigned confirm_button=SCE_CTRL_CIRCLE,back_button=SCE_CTRL_CROSS;
typedef struct {char name[VOU_FILE_NAME];uint64_t bytes;unsigned kind;} OfflineFile;
static OfflineFile offline_files[VOU_FILE_MAX];
static VouState offline;
static unsigned offline_count;
static int offline_scan_rc,offline_truncated;
static VouImportJob import_job;
static SceUID import_thread=-1;
static int import_confirm,import_notice;
static unsigned import_tick;
static VouCatalog catalog;
static int catalog_message;
#ifdef VOU_HOOK_CATALOG
static unsigned rule_menu,rule_confirm;
static int rule_builtin,rule_custom,rule_result;
#ifdef VTC_RELEASE_PRE1
static unsigned policy_mode,policy_fuzzy,policy_cursor;
static int policy_valid,policy_result;
static void policy_fuzzy_step(int delta){policy_fuzzy=vto_fuzzy_step(policy_fuzzy,delta);}
static void open_policy(void){policy_cursor=0;policy_result=0;policy_mode=0;policy_fuzzy=0;policy_valid=vou_policy_get(VOU_ROOT,games[offline.game].id,&policy_mode,&policy_fuzzy);offline.page=VOU_SUBTITLE;}
static void save_policy(void){if(!policy_valid||offline.game>=count)return;policy_result=vou_policy_set(VOU_ROOT,games[offline.game].id,policy_mode,policy_fuzzy)?1:-1;}
#define RULE_END 4u
#else
#define RULE_END 3u
#endif
#ifdef VTC_RELEASE_RC
#define RULE_FIRST 1u
#else
#define RULE_FIRST 0u
#endif
static void scan_rules(void){if(offline.game<count){rule_builtin=vou_rule_builtin_status(VOU_ROOT);rule_custom=vou_rule_custom_status(VOU_ROOT,games[offline.game].id);}}
static void apply_rule(void){
    unsigned action=rule_confirm;rule_confirm=0;if(!action||offline.game>=count||import_thread>=0)return;
    const char *title=games[offline.game].id;uint64_t nonce=sceKernelGetSystemTimeWide();int ok=0;
    if(action==1)ok=vou_rule_install_builtin(VOU_ROOT,"app0:hooks/profiles.vjhp");
    else if(action==2)ok=vou_rule_import_custom(VOU_ROOT,title,nonce);
    else if(action==3)ok=vou_rule_disable_custom(VOU_ROOT,title,nonce);
    scan_rules();rule_result=ok?1:-1;
}
#endif
static int import_running(void){unsigned s=vou_job_state(&import_job);return s==VOU_JOB_WORK||s==VOU_JOB_COMMIT;}
static void scan_catalog(void){
    if(import_thread>=0||offline.game>=count)return;
    catalog_message=vou_catalog_scan(&catalog,VOU_ROOT,games[offline.game].id)?0:-1;
    offline.pcursor=catalog.selected<catalog.count?catalog.selected:0;
    offline.pfirst=0;vou_scroll(&offline.pcursor,&offline.pfirst,catalog.count,0);
}
static int import_entry(SceSize n,void *p){(void)n;(void)p;vou_job_run(&import_job);return 0;}
static void start_import(void){
    import_confirm=0;
    if(import_thread>=0||offline.game>=count||offline.file>=offline_count)return;
    if(!vou_job_prepare(&import_job,VOU_ROOT,games[offline.game].id,offline_files[offline.file].name,sceKernelGetSystemTimeWide()))return;
    import_thread=sceKernelCreateThread("vtOfflineImport",import_entry,0x10000100,96*1024,0,0,0);
    if(import_thread<0||sceKernelStartThread(import_thread,0,0)<0){
        if(import_thread>=0)sceKernelDeleteThread(import_thread);
        import_thread=-1;import_job.result=VOU_JOB_DIR;__atomic_store_n(&import_job.state,VOU_JOB_FAIL,__ATOMIC_RELEASE);
    }
    import_notice=1;
}
static void dismiss_import(void){if(!import_running()&&import_thread<0){import_notice=0;if(vou_job_state(&import_job)==VOU_JOB_OK){offline.page=VOU_PACKS;scan_catalog();}}}

static void scan_offline(void){
    vou_rescan(&offline);offline_count=0;offline_truncated=0;offline_scan_rc=0;
    /* Only our independent application's directory tree. */
    if(!vou_make_dirs(VOU_ROOT)){offline_scan_rc=-1;return;}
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
#ifndef VOU_INTEGRATED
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
#endif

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
#ifndef VOU_INTEGRATED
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
#endif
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
#ifndef VOU_INTEGRATED
static int read_file(const char *p,void *buf,size_t max,size_t *used){
    SceUID f=sceIoOpen(p,SCE_O_RDONLY,0);if(f<0)return f;
    SceOff len=sceIoLseek(f,0,SCE_SEEK_END);
    if(len<=0||(uint64_t)len>max||sceIoLseek(f,0,SCE_SEEK_SET)<0){sceIoClose(f);return -1;}
    size_t n=0;while(n<(size_t)len){int k=sceIoRead(f,(char*)buf+n,(size_t)len-n);if(k<=0){sceIoClose(f);return -1;}n+=(size_t)k;}
    sceIoClose(f);*used=n;return 0;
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
            if(!memchr(ent.d_name,0,sizeof(ent.d_name))||!vita_game_id(ent.d_name))continue;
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
    offline.game=VOU_NONE;offline.gcursor=offline.gfirst=0;
}
#endif
static void offline_button(int x,int w,Label label,int active){
    box(x,440,w,48,active?0xff695132:0xff39332b);center(x,440,w,48,label,active?0xffffffff:0xff968a7c);
}
static void offline_file_size(char *s,size_t cap,uint64_t n){
    unsigned long long kib=(unsigned long long)(n/1024u);
    if(kib>=1024)snprintf(s,cap,"%llu.%02llu MiB",kib/1024,(kib%1024)*100/1024);
    else snprintf(s,cap,"%llu KiB",kib);
}
static Label hook_status(const char *title){
    if(!strcmp(title,"PCSG01157"))return ml_of_hook_ok;
    if(!strcmp(title,"PCSG00491"))return ml_of_hook_candidate;
#ifdef VOU_HOOK_CATALOG
    const VtHookEntry *entry=vt_hook_find(title);
    if(entry&&(entry->ported||entry->verified))return ml_of_hook_candidate;
    return ml_of_hook_absent;
#else
    return ml_of_hook_unknown;
#endif
}
static void draw_offline(void){
    const uint32_t white=0xfff7f7f7,muted=0xffd9cbb0,accent=0xff9cd4ec;
    box(0,0,W,H,0xff201710);box(0,0,W,76,0xff37291b);
    bitmap(24,10,ml_of_heading,white);bitmap(24,49,ml_of_preview,muted);
    Label pages[]={ml_my_games,ml_game_manage,ml_pack_list,ml_add_pack,
#ifdef VTC_RELEASE_PRE1
        ml_policy_title,
#else
        ml_sub_settings,
#endif
        ml_hook_manage};
    box(24,80,912,44,0xff332a22);bitmap(42,89,pages[offline.page],white);
    if(offline.page!=VOU_GAMES&&offline.game<count)txt(780,90,150,games[offline.game].id,accent);
    const Label *note=&ml_game_hint;
    Label action=ml_of_choose,prev=ml_prev,next=ml_next;
    int page_buttons=0,scan_button=0,select_button=1;
    char line[100];
    if(offline.page==VOU_HOME){
        if(offline.game<count){txt(32,133,896,names[offline.game],white);bitmap(32,166,hook_status(games[offline.game].id),accent);}
        Label cards[]={ml_pack_list,ml_add_pack,
#ifdef VOU_HOOK_CATALOG
            ml_hook_manage
#else
            ml_sub_settings
#endif
        };
        for(unsigned i=0;i<3;i++){
#if defined(VOU_INTEGRATED) && !defined(VOU_HOOK_CATALOG)
            if(i==2)break; /* Do not expose unconnected subtitle settings. */
#endif
            int y=200+(int)i*60;box(24,y,912,54,i==offline.menu?0xff554235:0xff332a22);bitmap(42,y+15,cards[i],white);txt(892,y+16,32,">",accent);}
        snprintf(line,sizeof(line),"%u",catalog.count);txt(650,216,85,line,accent);bitmap(738,216,ml_pack_count,muted);
        bitmap(24,388,catalog_message<0?ml_pack_error:catalog.selected<catalog.count?ml_pack_ready:ml_pack_unselected,muted);
        action=ml_open;note=&ml_manage_hint;
    }else if(offline.page==VOU_GAMES){
        bitmap(24,130,ml_of_game,muted);snprintf(line,sizeof(line),"%u%s",count,truncated?"+":"");txt(842,129,90,line,muted);
        if(!count)bitmap(30,178,ml_no_games,muted);
        for(unsigned row=0;row<VOU_ROWS&&offline.gfirst+row<count;row++){
            unsigned i=offline.gfirst+row;int y=152+(int)row*58;
            box(24,y,912,54,i==offline.gcursor?0xff554235:0xff332a22);
            txt(42,y+3,650,names[i],white);txt(42,y+28,180,games[i].id,muted);
            bitmap(240,y+29,hook_status(games[i].id),accent);
            if(i==offline.game)center(790,y+5,130,44,ml_of_selected,accent);
        }
        page_buttons=count>VOU_ROWS;select_button=count>0;action=ml_game_open;
    }else if(offline.page==VOU_PACKS){
        snprintf(line,sizeof(line),"%u%s",catalog.count,catalog.truncated?"+":"");txt(840,129,90,line,muted);
        if(!catalog.count)bitmap(32,170,catalog.error?ml_pack_error:ml_pack_empty,muted);
        for(unsigned row=0;row<VOU_ROWS&&offline.pfirst+row<catalog.count;row++){
            unsigned i=offline.pfirst+row;VouPack *p=&catalog.packs[i];int y=152+(int)row*58;
            box(24,y,912,54,i==offline.pcursor?0xff554235:0xff332a22);txt(42,y+3,700,p->source,white);
            snprintf(line,sizeof(line),"%u",p->rows);txt(42,y+28,110,line,muted);bitmap(154,y+30,ml_rows_short,muted);
            offline_file_size(line,sizeof(line),p->bytes);txt(246,y+28,180,line,muted);txt(440,y+28,300,p->id,muted);
            if(i==catalog.selected)center(790,y+5,130,44,ml_of_selected,accent);
        }
        if(catalog_message)bitmap(24,388,catalog_message>0?ml_pack_saved:ml_pack_error,muted);else if(catalog.invalid)bitmap(24,388,ml_pack_bad,muted);
        page_buttons=catalog.count>VOU_ROWS;scan_button=1;select_button=catalog.count>0&&!catalog.error;action=ml_pack_use;note=&ml_pack_hint;
    }else if(offline.page==VOU_SOURCES){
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
        page_buttons=offline_count>VOU_ROWS;scan_button=1;select_button=offline_count>0;note=&ml_source_hint;
        action=ml_of_import;
        if(offline.game>=count&&offline_count)note=&ml_of_need_game;
#ifdef VOU_HOOK_CATALOG
    }else if(offline.page==VOU_HOOK){
        bitmap(32,132,ml_hook_builtin,muted);bitmap(255,132,rule_builtin>0?ml_hook_valid:rule_builtin<0?ml_hook_invalid:ml_hook_absent,accent);
        bitmap(500,132,ml_hook_custom,muted);bitmap(680,132,rule_custom>0?ml_hook_valid:rule_custom<0?ml_hook_invalid:ml_hook_absent,accent);
        char path[128];snprintf(path,sizeof(path),"%s/%s.vjhook",VOU_IMPORT_DIR,games[offline.game].id);txt(32,169,896,path,white);
        Label rules[]={ml_hook_catalog_install,ml_hook_custom_import,ml_hook_custom_disable,ml_policy_title};
        for(unsigned i=RULE_FIRST;i<RULE_END;i++){int y=200+(int)(i-RULE_FIRST)*60;int enabled=i!=2||rule_custom!=0;box(24,y,912,54,enabled&&i==rule_menu?0xff554235:0xff332a22);bitmap(42,y+15,rules[i],enabled?white:muted);}
        if(rule_result)bitmap(24,388,rule_result>0?ml_hook_rule_saved:ml_hook_rule_failed,rule_result>0?accent:muted);
        action=ml_open;select_button=rule_menu!=2||rule_custom!=0;note=&ml_hook_rule_hint;
#endif
#ifdef VTC_RELEASE_PRE1
    }else if(offline.page==VOU_SUBTITLE){
        Label modes[]={ml_policy_off,ml_policy_auto,ml_policy_manual,ml_policy_pause};
        for(unsigned i=0;i<4;i++){int x=24+(int)(i%2)*460,y=152+(int)(i/2)*64;box(x,y,452,56,policy_mode==i?0xff695132:0xff332a22);center(x,y,452,56,modes[i],policy_cursor==0?white:muted);}
        box(24,290,912,64,policy_cursor==1?0xff554235:0xff332a22);bitmap(42,309,ml_policy_fuzzy,white);
        box(680,300,56,44,0xff40352d);center(680,300,56,44,ml_ascii['-'-32],white);box(864,300,56,44,0xff40352d);center(864,300,56,44,ml_ascii['+'-32],white);
        if(policy_fuzzy){snprintf(line,sizeof(line),"%u%%",vto_fuzzy_threshold(policy_fuzzy));txt(770,309,88,line,accent);}else center(740,295,120,54,ml_policy_no,accent);
        if(!policy_valid||policy_result)bitmap(24,388,policy_result>0?ml_policy_saved:ml_policy_bad,muted);
        action=ml_policy_save;select_button=policy_valid;note=&ml_policy_hint;
#endif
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
    offline_button(24,168,offline.page==VOU_GAMES?ml_return:ml_back,1);offline_button(208,112,prev,page_buttons);offline_button(328,112,next,page_buttons);
    offline_button(456,216,offline.page==VOU_PACKS?ml_refresh:ml_of_scan,scan_button);offline_button(688,248,action,select_button);
    bitmap(24,504,*note,muted);
#ifdef VOU_HOOK_CATALOG
    if(rule_confirm){Label rules[]={ml_hook_catalog_install,ml_hook_custom_import,ml_hook_custom_disable};box(96,118,768,316,0xff30231c);
        bitmap(120,140,ml_hook_rule_confirm,white);bitmap(120,193,rules[rule_confirm-1],white);bitmap(120,248,ml_hook_rule_keep,muted);bitmap(120,285,ml_hook_rule_restart,muted);
        box(120,364,330,52,0xff66574a);center(120,364,330,52,ml_of_cancel,white);box(510,364,330,52,0xff946b2d);center(510,364,330,52,ml_of_confirm,white);
    }
#endif
    if(import_confirm||import_notice){
        box(96,118,768,316,0xff30231c);
        unsigned s=vou_job_state(&import_job);
        if(import_confirm){
            bitmap(120,140,ml_of_confirm_import,white);bitmap(120,193,ml_of_bind,muted);
            txt(280,193,550,games[offline.game].id,white);bitmap(120,231,ml_of_file,muted);
            txt(280,231,550,offline_files[offline.file].name,white);
            bitmap(120,273,ml_of_format,muted);bitmap(120,310,ml_of_keep,muted);
            box(120,364,330,52,0xff66574a);center(120,364,330,52,ml_of_cancel,white);
            box(510,364,330,52,0xff946b2d);center(510,364,330,52,ml_of_confirm,white);
        }else{
            Label title=s==VOU_JOB_OK?ml_of_success:s==VOU_JOB_FAIL?ml_of_fail:s==VOU_JOB_CANCEL?ml_of_cancelled:s==VOU_JOB_COMMIT?ml_of_commit:ml_of_work;
            unsigned rows=vou_job_rows(&import_job),total=__atomic_load_n(&import_job.total,__ATOMIC_RELAXED);
            unsigned sec=import_running()?(unsigned)((sceKernelGetSystemTimeWide()-import_job.token)/1000000):import_job.elapsed_ms/1000;
            bitmap(120,140,title,white);bitmap(120,198,ml_of_rows,muted);
            if(total)snprintf(line,sizeof(line),"%u/%u (%u%%)",rows,total,(unsigned)((uint64_t)rows*100/total));else snprintf(line,sizeof(line),"%u",rows);
            txt(380,198,450,line,white);
            snprintf(line,sizeof(line),"%s   %02u:%02u",import_job.title,sec/60,sec%60);txt(120,238,710,line,muted);bitmap(120,273,ml_of_keep,muted);
            if(import_running()){
                box(120,313,720,12,0xff51483e);if(total){unsigned w=(unsigned)((uint64_t)rows*720/total);if(w)box(120,313,w>720?720:(int)w,12,accent);}else box(120+(int)(import_tick%13)*48,313,144,12,accent);
                if(s==VOU_JOB_WORK){box(510,364,330,52,0xff66574a);center(510,364,330,52,__atomic_load_n(&import_job.cancel,__ATOMIC_ACQUIRE)?ml_of_cancel_pending:ml_of_cancel,white);}
            }else{
                if(s==VOU_JOB_OK){bitmap(120,313,ml_of_not_active,muted);snprintf(line,sizeof(line),"R %llu W %llu S %llu RAM %llu KiB",(unsigned long long)import_job.read_calls,(unsigned long long)import_job.write_calls,(unsigned long long)import_job.sync_calls,(unsigned long long)(import_job.peak_bytes/1024));txt(120,338,720,line,muted);}
                else if(s==VOU_JOB_FAIL){snprintf(line,sizeof(line),"Error %d / %08X",import_job.result,(unsigned)import_job.detail);txt(120,310,710,line,white);}
                box(510,364,330,52,0xff66574a);center(510,364,330,52,ml_of_close,white);
            }
        }
    }
}
static void offline_select(void){
    if(offline.page==VOU_GAMES){vou_select(&offline,count,offline_count);if(offline.game<count){offline.menu=0;scan_catalog();offline.page=VOU_HOME;}}
    else if(offline.page==VOU_HOME&&offline.game<count){if(offline.menu==0){scan_catalog();offline.page=VOU_PACKS;}else if(offline.menu==1){scan_offline();offline.page=VOU_SOURCES;}else {
#ifdef VOU_HOOK_CATALOG
        offline.page=VOU_HOOK;rule_menu=RULE_FIRST;rule_confirm=0;rule_result=0;scan_rules();
#else
        offline.page=VOU_SUBTITLE;
#endif
    }}
#ifdef VOU_HOOK_CATALOG
    else if(offline.page==VOU_HOOK&&offline.game<count){
#ifdef VTC_RELEASE_PRE1
        if(rule_menu==3){open_policy();return;}
#endif
        if(rule_menu>=RULE_FIRST&&rule_menu<3&&(rule_menu!=2||rule_custom!=0))rule_confirm=rule_menu+1;}
#endif
#ifdef VTC_RELEASE_PRE1
    else if(offline.page==VOU_SUBTITLE)save_policy();
#endif
    else if(offline.page==VOU_PACKS){if(offline.game<count&&offline.pcursor<catalog.count&&!catalog.error)catalog_message=vou_catalog_select(&catalog,VOU_ROOT,games[offline.game].id,offline.pcursor)?1:-1;}
    else if(offline.page==VOU_SOURCES){vou_select(&offline,count,offline_count);if(offline.game<count&&offline.file<offline_count)import_confirm=1;}
    else vou_select(&offline,count,offline_count);
}
static void offline_back(void){
#ifdef VTC_RELEASE_PRE1
    if(offline.page==VOU_SUBTITLE){offline.page=VOU_HOOK;return;}
#endif
#ifdef VOU_INTEGRATED
    if(offline.page==VOU_HOME){done=1;return;}
#endif
    if(offline.page==VOU_GAMES){done=1;return;}offline.page=vou_back_page(offline.page);if(offline.page==VOU_GAMES)offline.game=VOU_NONE;}
static void offline_move(int delta){
    if(offline.page==VOU_HOME){int n=(int)offline.menu+delta;
#if defined(VOU_INTEGRATED) && !defined(VOU_HOOK_CATALOG)
        offline.menu=(unsigned)(n<0?0:n>1?1:n);
#else
        offline.menu=(unsigned)(n<0?0:n>2?2:n);
#endif
    }
#ifdef VOU_HOOK_CATALOG
    else if(offline.page==VOU_HOOK){int n=(int)rule_menu+delta;rule_menu=(unsigned)(n<(int)RULE_FIRST?(int)RULE_FIRST:n>=(int)RULE_END?(int)RULE_END-1:n);}
#endif
#ifdef VTC_RELEASE_PRE1
    else if(offline.page==VOU_SUBTITLE)policy_cursor=delta<0?0:1;
#endif
    else if(offline.page==VOU_PACKS)vou_scroll(&offline.pcursor,&offline.pfirst,catalog.count,delta);
    else vou_move(&offline,count,offline_count,delta);
}
static void offline_step(int delta){
#ifdef VTC_RELEASE_PRE1
    if(offline.page==VOU_SUBTITLE){if(policy_valid){if(policy_cursor==0)policy_mode=(policy_mode+(delta<0?3:1))%4;else policy_fuzzy_step(delta);policy_result=0;}return;}
#endif
    if(offline.page==VOU_SUBTITLE)vou_font(&offline,delta<0?-2:2);
    else if(offline.page!=VOU_HOME)offline_move(delta*(int)VOU_ROWS);
}
static void offline_tap(int x,int y){
#ifdef VOU_HOOK_CATALOG
    if(rule_confirm){if(y>=364&&y<416){if(x>=120&&x<450)rule_confirm=0;else if(x>=510&&x<840)apply_rule();}return;}
    if(offline.page==VOU_HOOK){int menu=vou_menu_at(x,y);if(menu>=0){if((unsigned)menu+RULE_FIRST<RULE_END){rule_menu=(unsigned)menu+RULE_FIRST;offline_select();}return;}}
#endif
#ifdef VTC_RELEASE_PRE1
    if(offline.page==VOU_SUBTITLE&&policy_valid){if(x>=24&&x<936&&y>=152&&y<272){unsigned i=(unsigned)(y-152)/64*2+(unsigned)(x-24)/460;if(i<4&&(y-152)%64<56&&(x-24)%460<452){policy_mode=i;policy_cursor=0;policy_result=0;}return;}if(x>=24&&x<936&&y>=290&&y<354){policy_cursor=1;if(x>=680&&x<736)policy_fuzzy_step(-1);else if(x>=864&&x<920)policy_fuzzy_step(1);policy_result=0;return;}}
#endif
    if(import_confirm){if(y>=364&&y<416){if(x>=120&&x<450)import_confirm=0;else if(x>=510&&x<840)start_import();}return;}
    if(import_notice){if(y>=364&&y<416&&x>=510&&x<840){if(import_running())vou_job_cancel(&import_job);else dismiss_import();}return;}
    if(offline.page==VOU_HOME){int menu=vou_menu_at(x,y);
#if defined(VOU_INTEGRATED) && !defined(VOU_HOOK_CATALOG)
        if(menu>=2)return;
#endif
        if(menu>=0){offline.menu=(unsigned)menu;offline_select();return;}}
    int row=vou_row_at(x,y);
    if(row>=0&&(offline.page==VOU_GAMES||offline.page==VOU_PACKS||offline.page==VOU_SOURCES)){
        unsigned i=(offline.page==VOU_GAMES?offline.gfirst:offline.page==VOU_PACKS?offline.pfirst:offline.ffirst)+(unsigned)row;
        if(offline.page==VOU_GAMES&&i<count){offline.gcursor=i;offline_select();}
        else if(offline.page==VOU_PACKS&&i<catalog.count)offline.pcursor=i;
        else if(offline.page==VOU_SOURCES&&i<offline_count){offline.fcursor=i;vou_select(&offline,count,offline_count);}
        return;
    }
    if(offline.page==VOU_SUBTITLE&&y>=160&&y<206&&x>=394&&x<902){unsigned i=(unsigned)(x-394)/174;if(i<VOU_TRIGGER_COUNT&&(x-394)%174<160)offline.trigger=i;return;}
    switch(vou_footer_at(x,y)){
    case VOU_BACK:offline_back();break;
    case VOU_PREV:offline_step(-1);break;
    case VOU_NEXT:offline_step(1);break;
    case VOU_RESCAN:if(offline.page==VOU_PACKS)scan_catalog();else if(offline.page==VOU_SOURCES)scan_offline();break;
    case VOU_SELECT:offline_select();break;
    default:break;
    }
}
static void offline_pad(unsigned press){
#ifdef VOU_HOOK_CATALOG
    if(rule_confirm){if(press&back_button)rule_confirm=0;else if(press&confirm_button)apply_rule();return;}
#endif
    if(import_confirm){if(press&back_button)import_confirm=0;else if(press&confirm_button)start_import();return;}
    if(import_notice){if(press&(confirm_button|back_button)){if(import_running())vou_job_cancel(&import_job);else dismiss_import();}return;}
    if(press&back_button){offline_back();return;}
    if(press&SCE_CTRL_L1)offline_step(-1);
    else if(press&SCE_CTRL_R1)offline_step(1);
    else if(press&SCE_CTRL_UP)offline_move(-1);
    else if(press&SCE_CTRL_DOWN)offline_move(1);
    else if(press&SCE_CTRL_LEFT)offline_step(-1);
    else if(press&SCE_CTRL_RIGHT)offline_step(1);
    else if(press&SCE_CTRL_TRIANGLE){if(offline.page==VOU_PACKS)scan_catalog();else if(offline.page==VOU_SOURCES)scan_offline();}
    else if(press&confirm_button)offline_select();
}
#ifdef VOU_INTEGRATED
int vou_view_open(const char *title,const char *name,SceFontHandle shared_font,unsigned confirm,unsigned back){
    if(import_thread>=0||!title||!name||!vita_game_id(title)||!shared_font)return 0;
    font=shared_font;confirm_button=confirm;back_button=back;count=1;truncated=0;
    memcpy(games[0].id,title,10);snprintf(names[0],sizeof(names[0]),"%s",name);
    vou_init(&offline);offline.game=0;offline.page=VOU_HOME;done=0;import_notice=import_confirm=0;import_tick=0;
#ifdef VOU_HOOK_CATALOG
    rule_confirm=rule_menu=0;rule_result=0;
#endif
    scan_catalog();return 1;
}
int vou_view_active(void){return !done&&count!=0;}
int vou_view_tick(void){
    if(import_notice&&import_thread>=0){
        if(!import_running()){sceKernelWaitThreadEnd(import_thread,0,0);sceKernelDeleteThread(import_thread);import_thread=-1;return 1;}
        return ++import_tick%4==0;
    }
    return 0;
}
void vou_view_draw(uint32_t *buffer){fb=buffer;draw_offline();}
void vou_view_pad(unsigned press){if(press)offline_pad(press);}
void vou_view_tap(int x,int y){offline_tap(x,y);}
#else
int main(void){
    SceUID mem=sceKernelAllocMemBlock("vtOfflineFB",SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,4*1024*1024,0);
    if(mem<0||sceKernelGetMemBlockBase(mem,(void**)&fb)<0)return 1;
    init_font();if(!font){sceKernelFreeMemBlock(mem);return 2;}
    init_buttons();vou_init(&offline);scan();scan_offline();
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START);
    unsigned old=0;int was_touch=0,tx=0,ty=0,redraw=1;
    uint32_t *buffers=fb;unsigned frame=0;
    while(!done){
        SceCtrlData pad={0};sceCtrlPeekBufferPositive(0,&pad,1);unsigned press=pad.buttons&~old;old=pad.buttons;
        if(press){offline_pad(press);redraw=1;}
        SceTouchData d={0};int touch=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&d,1)>0&&d.reportNum>0;
        if(touch){tx=d.report[0].x/2;ty=d.report[0].y/2;}
        if(was_touch&&!touch){offline_tap(tx,ty);redraw=1;}
        was_touch=touch;if(done)break;
        if(import_notice&&import_thread>=0){
            if(!import_running()){
                /* Wait only after terminal state, so the UI never blocks on I/O. */
                sceKernelWaitThreadEnd(import_thread,0,0);sceKernelDeleteThread(import_thread);import_thread=-1;redraw=1;
            }else if(++import_tick%4==0)redraw=1;
        }
        if(redraw){
            fb=buffers+frame*W*H;draw_offline();SceDisplayFrameBuf f={sizeof(f),fb,PITCH,0,W,H};
            if(sceDisplaySetFrameBuf(&f,SCE_DISPLAY_SETBUF_NEXTFRAME)<0)break;
            sceDisplayWaitVblankStart();frame^=1;redraw=0;
        }
        sceKernelDelayThread(25000);
    }
    if(font)sceFontClose(font);
    if(fontlib)sceFontDoneLib(fontlib);
    sceKernelExitProcess(0);return 0;
}
#endif
