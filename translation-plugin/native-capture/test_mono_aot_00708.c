#include "mono_aot_00708.h"
#include <assert.h>
#include <stdio.h>
static uint8_t code[0x20000],data[0x10000];
static void w(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void h16(uint8_t *p,unsigned x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
/* Real V9 screenshots show hundreds of trampoline exports between the
 * methods entry and the final assembly identity. Exercise both limits. */
static void large_table_test(void){
    memset(code,0,sizeof(code));memset(data,0,sizeof(data));
    VmaRegion r[2]={{0x82000000,sizeof(code),code},{0x84000000,sizeof(data),data}};
    const char *names[]={"methods","methods_end","code_offsets","mono_assembly_guid","mono_aot_version","mono_aot_file_info","mono_aot_assembly_name"};
    uint32_t vals[]={r[0].base+0x1000,r[0].base+0x10000,r[1].base+0x4000,r[0].base+0x500,r[0].base+0x560,r[1].base+0x3000,r[0].base+0x540};
    strcpy((char*)code+0x500,"7a79ae13-44ba-4bb5-91f8-daff0fc5082c");strcpy((char*)code+0x540,"Assembly-CSharp");strcpy((char*)code+0x560,"67");
    unsigned buckets=1543,next=buckets;uint8_t *h=code+0x16000;
    h16(h,buckets);w(data,r[0].base+0x16000);
    for(unsigned i=0;i<707;i++){
        unsigned a;uint32_t value;
        if(i==0||i>=701){unsigned j=i==0?0:i-700;a=j*48;strcpy((char*)code+a,names[j]);value=vals[j];}
        else {a=0x10000+i*24;snprintf((char*)code+a,24,"utrc_%u",11780+i);value=r[0].base+0x2000+i*4;}
        w(data+4+8*i,r[0].base+a);w(data+8+8*i,value);
        unsigned b=vma_hash((const char*)code+a)%buckets;uint8_t *e=h+2+4*b;
        while(vma_half(e)){unsigned n=vma_half(e+2);if(!n){n=next++;h16(e+2,n);}e=h+2+4*n;}
        h16(e,i+1);
    }
    for(unsigned i=0;i<6261;i++)w(data+0x4000+4*i,4*i);
    VmaResult x;vma_scan(r,&x);assert(x.matches==1&&x.hash_distance==706&&x.hash_fields==127&&x.hash_valid==6261&&x.off[0]==0x1000+4*5268);
    assert(vma_method_end(r,&x,x.off[2])==x.off[2]+4u);assert(!vma_method_end(r,&x,0));
    h16(h,0);vma_scan(r,&x);assert(!x.matches&&!x.off[0]);
}
int main(void){
    memset(code,0,sizeof(code));memset(data,0,sizeof(data));
    VmaRegion r[2]={{0x82000000,sizeof(code),code},{0x84000000,sizeof(data),data}};
    const char *names[]={"methods","$non_identifier","methods_end","code_offsets","mono_assembly_guid","mono_aot_assembly_name","mono_aot_version","mono_aot_file_info"};
    uint32_t vals[]={r[0].base+0x1000,0,r[0].base+0x10000,r[1].base+0x1000,r[0].base+0x500,r[0].base+0x540,r[0].base+0x560,r[1].base+0x200};
    const unsigned buckets=11;unsigned next=buckets;uint8_t *h=code+0x800;
    h16(h,buckets);w(data,r[0].base+0x800);
    for(unsigned i=0;i<8;i++){
        strcpy((char*)code+i*48,names[i]);w(data+4+8*i,r[0].base+i*48);w(data+8+8*i,vals[i]);
        unsigned b=vma_hash(names[i])%buckets;uint8_t *e=h+2+4*b;
        while(vma_half(e)){
            unsigned n=vma_half(e+2);if(!n){n=next++;h16(e+2,n);}e=h+2+4*n;
        }
        h16(e,i+1);
    }
    strcpy((char*)code+0x500,"7a79ae13-44ba-4bb5-91f8-daff0fc5082c");strcpy((char*)code+0x540,"Assembly-CSharp");strcpy((char*)code+0x560,"67");
    for(unsigned i=0;i<6261;i++)w(data+0x1000+4*i,4*i);
    VmaResult x;
    vma_scan(r,&x);assert(x.matches==1&&x.hash_fields==127&&x.off[0]==0x1000+4*5268&&x.off[1]==0x1000+4*2200&&x.off[2]==0x1000+4*5256);
    strcpy((char*)code+0x560,"68");vma_scan(r,&x);assert(!x.matches&&!x.off[0]);strcpy((char*)code+0x560,"67");
    strcpy((char*)code+0x500,"2B5581A3-150C-4312-B778-4F35DEB51C85");vma_scan(r,&x);assert(!x.matches&&!x.off[0]);strcpy((char*)code+0x500,"7a79ae13-44ba-4bb5-91f8-daff0fc5082c");
    w(data+0x1000+4*5268,0x1000000);vma_scan(r,&x);assert(!x.matches&&!x.off[0]);w(data+0x1000+4*5268,4*5268);
    memcpy(data+0x300,data,76);vma_scan(r,&x);assert(x.matches==2&&!x.off[0]);memset(data+0x300,0,76);
    h16(h,0);vma_scan(r,&x);assert(!x.matches&&!x.off[0]);
    large_table_test();puts("AOT hash mapping, V8 split and V9 large-table regression, GUID, version, range and ambiguity tests PASS");return 0;
}
