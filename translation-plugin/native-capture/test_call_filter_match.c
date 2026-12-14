#define VTH_GENERIC_HOOKS 1
#include "call_filter_match.h"
#include "call_prefilter.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static VjoHookProfile p;
static unsigned u32(const uint8_t *s){return (unsigned)s[0]|(unsigned)s[1]<<8|(unsigned)s[2]<<16|(unsigned)s[3]<<24;}
typedef struct {const char *a,*b,*reject;unsigned calls;} Fixture;
static size_t exact(void *ctx,char *s,size_t n){
    Fixture *f=ctx;f->calls++;
    if(f->reject&&!strcmp(s,f->reject))return VTH_CALL_REJECT;
    return (f->a&&!strcmp(s,f->a))||(f->b&&!strcmp(s,f->b))?n:0;
}
static size_t check(VtCallFilters *f,const char *raw,Fixture *db){
    char out[VTH_CAPTURE_CAP];
    return vt_call_filter_match(f,(const uint8_t*)raw,(unsigned)strlen(raw),VJO_HOOK_ENC_AUTO,out,sizeof(out),exact,db);
}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *file=fopen(argv[1],"rb");assert(file);
    assert(!fseek(file,0,SEEK_END));long sz=ftell(file);assert(sz>=16);
    rewind(file);uint8_t *data=malloc((size_t)sz);assert(data&&fread(data,1,(size_t)sz,file)==(size_t)sz&&!fclose(file));
    assert(!memcmp(data,"vjohkdb1",8));
    unsigned titles=u32(data+8),covered=0,max=0,ids[256]={0},unique=0;
    const uint8_t *scr=0,*ife_profile=0;unsigned scr_n=0,ife_n=0;
    for(unsigned i=0;i<titles;i++){
        assert(16u+(i+1u)*20u<=(unsigned)sz);
        const uint8_t *row=data+16u+20u*i;unsigned off=u32(row+12),n=u32(row+16);
        assert(off<=(unsigned)sz&&n<=(unsigned)sz-off&&n<=sizeof(p.raw));
        char title[10];memcpy(title,row,9);title[9]=0;
        memcpy(p.raw,data+off,n);assert(vjo_hook_profile_parse(&p,title,n));
        VtCallFilters f=vt_call_filters(&p);assert(!f.overflow);
        covered+=!!f.count;if(f.count>max)max=f.count;
        for(unsigned j=0;j<f.count;j++)if(!ids[f.items[j].filter]++)unique++;
        if(!strcmp(title,"PCSG01282")){scr=data+off;scr_n=n;}
        if(!strcmp(title,"PCSG00530")){ife_profile=data+off;ife_n=n;}
    }
    assert(titles==213&&covered==168&&max==4&&unique==117);
    printf("All %u pinned profiles parsed; %u titles, %u unique filter IDs, max %u pairs/title\n",titles,covered,unique,max);
    assert(ife_profile&&ife_n<=sizeof(p.raw));memcpy(p.raw,ife_profile,ife_n);assert(vjo_hook_profile_parse(&p,"PCSG00530",ife_n));
    VtCallFilters ife=vt_call_filters(&p),none=vt_call_filters(0);
    /* Synthetic Japanese fixtures with punctuation occupying the original
     * 16-byte window. Do not publish private game scripts or diagnostics. */
    assert(vt_call_ifengine(&ife));
    static const uint8_t cp[]={0x23,0x53,0x63,0x61,0x6c,0x65,0x5b,0x31,0x2e,0x30,0x5d,0x81,0x63,0x81,0x63,0x82,0xa0,0x82,0xa2,0x23,0x6e};
    assert(!vjo_place_text_prefilter(cp,sizeof(cp)));
    assert(vt_call_prefilter(&ife,cp,sizeof(cp))&&!vt_call_prefilter(&none,cp,sizeof(cp)));
    assert(vt_call_prefilter(&ife,cp+11,sizeof(cp)-11));
    char filtered[VTH_CAPTURE_CAP];Fixture probe={"……あい",0,0,0};
    assert(vt_call_filter_match(&ife,cp,sizeof(cp),VJO_HOOK_ENC_AUTO,filtered,sizeof(filtered),exact,&probe)==strlen(probe.a));
    const char *utf="#Scale[1.0]……あい#n";
    assert(vt_call_prefilter(&ife,(const uint8_t*)utf,(unsigned)strlen(utf)));
    const char *invalid[]={"#Scale[1.0]","#Scale[1.0]1234567890","#Scale[1.]……あい","#Scale[bad]……あい","#Scale[1.0……あい","#Ruby[……あい]","#Unknown[1.0]……あい"};
    for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++){
        const uint8_t *s=(const uint8_t*)invalid[i];unsigned n=(unsigned)strlen(invalid[i]);
        assert(vt_call_prefilter(&ife,s,n)==vjo_place_text_prefilter(s,n));
    }
    for(unsigned n=0;n<sizeof(cp);n++)(void)vt_call_prefilter(&ife,cp,n);
    VtCallFilters overflow=ife;overflow.overflow=1;assert(!vt_call_prefilter(&overflow,cp,sizeof(cp)));
    /* Weak lane accepts short complete strings, not arbitrary binary. */
    static const uint8_t short_cp[]={0x23,0x53,0x63,0x61,0x6c,0x65,0x5b,0x31,0x2e,0x30,0x5d,0x81,0x63,0x82,0xa0,0x81,0x63,0x81,0x42,0x23,0x6e};
    assert(!vt_call_prefilter(&ife,short_cp,sizeof(short_cp)));
    assert(vt_call_short_kind(&ife,short_cp,sizeof(short_cp))==VT_SHORT_DIALOGUE);
    assert(vt_call_short_verified(&ife,short_cp,sizeof(short_cp))==VT_SHORT_DIALOGUE);
    assert(!vt_call_short_kind(&none,short_cp,sizeof(short_cp)));
    probe=(Fixture){"…あ…。",0,0,0};
    assert(vt_call_filter_match(&ife,short_cp,sizeof(short_cp),VJO_HOOK_ENC_AUTO,filtered,sizeof(filtered),exact,&probe)==strlen(probe.a));
    const char *shorts[]={"あ","え？","……","！？","?","――","#n","abc","#Scale[bad]…あ…","あい","\xe3\x81"};
    unsigned kinds[]={VT_SHORT_WORD,VT_SHORT_WORD,VT_SHORT_PUNCT,VT_SHORT_PUNCT,VT_SHORT_PUNCT,VT_SHORT_PUNCT,0,0,0,0,0};
    for(unsigned i=0;i<sizeof(kinds)/sizeof(kinds[0]);i++){
        const uint8_t *s=(const uint8_t*)shorts[i];unsigned n=(unsigned)strlen(shorts[i]);
        /* A truncated UTF-8 sequence can be a valid CP932 cell; strict
         * UTF-8 parsing alone must reject it, AUTO follows its CP932 map. */
        if(i+1u==sizeof(kinds)/sizeof(kinds[0])){assert(!vt_short_utf8(s,n));continue;}
        assert(vt_call_short_verified(&ife,s,n)==kinds[i]);
    }
    static const uint8_t invalid_cp[]={0x81,0x63,0x88,0x40,0x81,0x63}; /* unmapped cell */
    assert(!vt_call_short_verified(&ife,invalid_cp,sizeof(invalid_cp)));
    assert(vt_call_punct_key("……！？",strlen("……！？"))&&!vt_call_punct_key("…あ…",strlen("…あ…")));
    for(unsigned n=0;n<sizeof(short_cp);n++)(void)vt_call_short_verified(&ife,short_cp,n);
    assert(scr&&scr_n<=sizeof(p.raw));memcpy(p.raw,scr,scr_n);assert(vjo_hook_profile_parse(&p,"PCSG01282",scr_n));
    VtCallFilters f=vt_call_filters(&p);
    assert(f.count==2&&f.items[0].filter==VJO_RF_PCSG01282&&!none.count);
    const char *raw="\\n陽が沈み、夜が来るまでの一瞬の空の色。\\d";
    Fixture db={"陽が沈み、夜が来るまでの一瞬の空の色。",0,0,0};
    assert(!check(&none,raw,&db)&&db.calls==1);
    db.calls=0;assert(check(&f,raw,&db)==strlen(db.a));
    db.calls=0;assert(check(&f,db.a,&db)==strlen(db.a)&&db.calls==1);
    db.a="あいうえお";assert(check(&f,"#STAND\\a.bmp 1#@mFF0000$あい$@0\\uうえお\\d",&db)==strlen(db.a));
    db.a="あい\nうえお";assert(check(&f,"\\nあい\\nうえお\\d",&db)==strlen(db.a));
    db.a="違う";assert(!check(&f,raw,&db));
    /* Real filters disagree on this markup; never pick an arbitrary
     * result just because both alternatives are present in the DB. */
    const char *tagged="$あいうえお$\\d";char a[VTH_CAPTURE_CAP],b[VTH_CAPTURE_CAP],original[VTH_CAPTURE_CAP];
    size_t an=vjo_luna_text_filter(0,f.items[0].filter,f.items[0].encoding,(const uint8_t*)tagged,(unsigned)strlen(tagged),VJO_HOOK_ENC_UTF8,a,sizeof(a));
    size_t bn=vjo_luna_text_filter(0,f.items[1].filter,f.items[1].encoding,(const uint8_t*)tagged,(unsigned)strlen(tagged),VJO_HOOK_ENC_UTF8,b,sizeof(b));
    assert(vjo_hook_clean(a,an)&&vjo_hook_clean(b,bn)&&strcmp(a,b)&&strcmp(a,tagged)&&strcmp(b,tagged));
    db=(Fixture){a,b,0,0};assert(!check(&f,tagged,&db));
    db=(Fixture){a,0,tagged,0};assert(!check(&f,tagged,&db)&&db.calls==1);
    db=(Fixture){a,0,b,0};assert(!check(&f,tagged,&db));
    db=(Fixture){a,0,0,0};assert(check(&f,tagged,&db)==strlen(a));
    memcpy(original,tagged,strlen(tagged)+1);db=(Fixture){original,a,0,0};assert(check(&f,tagged,&db)==strlen(tagged)&&db.calls==1);
    vjo_hook_profile_clear();free(data);
    puts("Observed SCR dialogue, exact-first, multiline/markup, missing profile, ambiguity and conflicting filters PASS");
}
