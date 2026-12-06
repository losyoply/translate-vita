/* GPL-3.0. Local, user-confirmed temporary loader. No taiHEN config edits,
 * no automatic startup, no other module operations, no network. */
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <taihen.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "manager_labels.h"
#ifndef VTB_LOADER_PATH
#define VTB_LOADER_PATH "ux0:data/vitatranslate_offline_broker.v6a.skprx"
#endif
#define PATH VTB_LOADER_PATH
#define PAYLOAD "app0:broker.skprx"
static uint32_t *fb;
static SceUID loaded=-1;
static int attempted;
static char status[80]="Ready. No changes made.";
static unsigned char a[4096],b[4096];
static int identical(void){
    SceIoStat x,y;if(sceIoGetstat(PATH,&x)<0||sceIoGetstat(PAYLOAD,&y)<0||!SCE_S_ISREG(x.st_mode)||!SCE_S_ISREG(y.st_mode)||x.st_size!=y.st_size||x.st_size<=0||x.st_size>65536)return 0;
    int f=sceIoOpen(PATH,SCE_O_RDONLY,0),g=sceIoOpen(PAYLOAD,SCE_O_RDONLY,0),ok=0;
    if(f>=0&&g>=0){uint32_t left=(uint32_t)x.st_size;ok=1;while(left){unsigned n=left>sizeof(a)?sizeof(a):left;int m=sceIoRead(f,a,n),k=sceIoRead(g,b,n);if(m!=(int)n||k!=(int)n||memcmp(a,b,n)){ok=0;break;}left-=n;}if(ok&&(sceIoRead(f,a,1)!=0||sceIoRead(g,b,1)!=0))ok=0;}
    if(f>=0&&sceIoClose(f)<0)ok=0;
    if(g>=0&&sceIoClose(g)<0)ok=0;
    return ok;
}
static void load_once(void){
    if(attempted)return;
    if(!identical()){snprintf(status,sizeof(status),"File mismatch. No module loaded.");return;}
    attempted=1;loaded=taiLoadStartKernelModule(PATH,0,NULL,0);
    if(loaded<0)snprintf(status,sizeof(status),"Load failed: %08X. Do not retry.",(unsigned)loaded);
    else snprintf(status,sizeof(status),"Loaded for this boot: %08X.",(unsigned)loaded);
}
static void line(int x,int y,const char *s,uint32_t color){for(;*s&&x+16<960;s++,x+=13){unsigned c=(unsigned char)*s;if(c<32||c>126)c='?';Label l=ml_ascii[c-32];for(unsigned j=0;j<l.h;j++)for(unsigned i=0;i<l.w;i++)if((l.bits[j*(l.w/8)+i/8]>>(7-i%8))&1u)fb[(y+j)*960+x+i]=color;}}
static void draw(void){for(unsigned i=0;i<960u*544u;i++)fb[i]=0xff201810;line(30,30,"Vita Translate Offline - Temporary Broker Test",0xffffffff);line(30,100,"Close the game completely before loading.",0xffb8e6f0);line(30,155,"START : Load verified read-only broker once",0xffffffff);line(30,195,"CIRCLE: Exit loader without further changes",0xffffffff);line(30,265,"No boot config change. Reboot removes the broker.",0xffb8e6f0);line(30,355,status,0xff9defff);line(30,405,"Wait for confirmation before opening the game.",0xffb8e6f0);SceDisplayFrameBuf f={sizeof(f),fb,960,0,960,544};sceDisplaySetFrameBuf(&f,SCE_DISPLAY_SETBUF_NEXTFRAME);sceDisplayWaitVblankStart();}
int main(void){SceUID mem=sceKernelAllocMemBlock("vtBrokerLoader",SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,4*1024*1024,0);if(mem<0||sceKernelGetMemBlockBase(mem,(void**)&fb)<0)return 1;draw();unsigned old=0;int armed=0;for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);unsigned press=p.buttons&~old;old=p.buttons;if(!old)armed=1;if(armed&&(press&SCE_CTRL_CIRCLE))break;if(armed&&(press&SCE_CTRL_START)){load_once();draw();}sceKernelDelayThread(25000);}sceKernelExitProcess(0);return 0;}
