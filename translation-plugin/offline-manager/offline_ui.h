/* GPL-3.0. Shared layout and navigation model. No platform API or I/O.
 * Preview selections are intentionally drafts until the persistence and
 * runtime adapters are wired. One index per file, no automatic activation. */
#ifndef VT_OFFLINE_UI_H
#define VT_OFFLINE_UI_H
#include <stddef.h>
#include <string.h>
#define VOU_ROWS 4u
#define VOU_NONE ((unsigned)-1)
#define VOU_FILE_MAX 128u
#define VOU_FILE_NAME 256u
#define VOU_ROOT "ux0:data/VitaTranslateOffline"
#define VOU_IMPORT_DIR VOU_ROOT "/import"
enum { VOU_GAMES, VOU_HOME, VOU_PACKS, VOU_SOURCES, VOU_SUBTITLE, VOU_HOOK, VOU_PAGE_COUNT };
enum { VOU_AUTO, VOU_MANUAL, VOU_PAUSE, VOU_TRIGGER_COUNT };
enum { VOU_EMPTY, VOU_JSON, VOU_SQLITE };
enum { VOU_SELECT, VOU_RESCAN, VOU_BACK, VOU_PREV, VOU_NEXT, VOU_NOOP };
typedef struct {unsigned page,game,file,gcursor,fcursor,gfirst,ffirst,pcursor,pfirst,menu,trigger,font;} VouState;
static inline void vou_init(VouState *s){memset(s,0,sizeof(*s));s->game=s->file=VOU_NONE;s->font=26;}
static inline void vou_page(VouState *s,unsigned p){if(p<VOU_PAGE_COUNT)s->page=p;}
static inline unsigned vou_back_page(unsigned page){return page==VOU_HOME?VOU_GAMES:page==VOU_GAMES?VOU_GAMES:VOU_HOME;}
static inline unsigned vou_clamp(unsigned i,unsigned count){return !count?0:i<count?i:count-1;}
static inline void vou_scroll(unsigned *cursor,unsigned *first,unsigned count,int delta){
    if(!count){*cursor=*first=0;return;}
    unsigned c=vou_clamp(*cursor,count);
    if(delta<0){unsigned d=(unsigned)(-delta);c=c<d?0:c-d;}
    else {unsigned d=(unsigned)delta;c=d>=count-c?count-1:c+d;}
    *cursor=c;
    if(*first>c)*first=c;
    if(c-*first>=VOU_ROWS)*first=c-VOU_ROWS+1;
}
static inline void vou_move(VouState *s,unsigned games,unsigned files,int delta){
    if(s->page==VOU_GAMES)vou_scroll(&s->gcursor,&s->gfirst,games,delta);
    if(s->page==VOU_SOURCES)vou_scroll(&s->fcursor,&s->ffirst,files,delta);
}
static inline void vou_select(VouState *s,unsigned games,unsigned files){
    if(s->page==VOU_GAMES&&s->gcursor<games)s->game=s->gcursor;
    if(s->page==VOU_SOURCES&&s->fcursor<files)s->file=s->fcursor;
    if(s->page==VOU_SUBTITLE)s->trigger=(s->trigger+1)%VOU_TRIGGER_COUNT;
}
static inline void vou_rescan(VouState *s){s->file=VOU_NONE;s->fcursor=s->ffirst=0;}
static inline void vou_font(VouState *s,int delta){int n=(int)s->font+delta;s->font=(unsigned)(n<16?16:n>36?36:n);}
static inline unsigned vou_file_kind(const char *name){
    if(!name||!*name||strlen(name)>=VOU_FILE_NAME||strchr(name,'/')||strchr(name,'\\')||strchr(name,':'))return VOU_EMPTY;
    const char *dot=strrchr(name,'.');if(!dot||dot==name)return VOU_EMPTY;
    char ext[9]={0};size_t n=strlen(dot);if(n>=sizeof(ext))return VOU_EMPTY;
    for(size_t i=0;i<n;i++){char c=dot[i];ext[i]=c>='A'&&c<='Z'?c+32:c;}
    if(!strcmp(ext,".json"))return VOU_JSON;
    if(!strcmp(ext,".sqlite")||!strcmp(ext,".sqlite3")||!strcmp(ext,".db"))return VOU_SQLITE;
    return VOU_EMPTY;
}
/* Exact shared geometry: 960x544. Touch action tests exercise boundaries. */
static inline int vou_menu_at(int x,int y){if(x<24||x>=936||y<200||y>=380)return -1;unsigned off=(unsigned)(y-200);return off%60<54?(int)(off/60):-1;}
static inline int vou_row_at(int x,int y){if(x<24||x>=936||y<152||y>=384)return -1;unsigned off=(unsigned)(y-152);return off%58<54?(int)(off/58):-1;}
static inline unsigned vou_footer_at(int x,int y){
    if(y<440||y>=488)return VOU_NOOP;
    if(x>=24&&x<192)return VOU_BACK;
    if(x>=208&&x<320)return VOU_PREV;
    if(x>=328&&x<440)return VOU_NEXT;
    if(x>=456&&x<672)return VOU_RESCAN;
    if(x>=688&&x<936)return VOU_SELECT;
    return VOU_NOOP;
}
#endif
