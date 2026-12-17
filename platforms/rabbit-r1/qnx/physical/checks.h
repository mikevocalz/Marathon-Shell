struct range {uint64_t lo,end;};
struct arena {struct range r[96]; unsigned count;};
static int add(struct arena *a,uint64_t lo,uint64_t n) {
    if(!n||n>UINT64_MAX-lo||a->count>=96)return 0;
    a->r[a->count++]=(struct range){lo,lo+n};return 1;
}
static uint64_t prop(const void *t,int node,const char *k) {
    int l;const void *p=fdt_getprop(t,node,k,&l);
    if(!p)return UINT64_MAX;
    return l==4?fdt32_ld(p):l==8?fdt64_ld(p):UINT64_MAX;
}
static int place(struct arena *a,uint64_t lo,uint64_t end,uint64_t size,uint64_t align) {
    if(!size||!align||(align&(align-1))||lo<0x40000000||end>0x140000000||end<=lo)return 0;
    for(unsigned j=0;j<=a->count && size<=end-lo;j++){
        uint64_t x=(end-size)&~(align-1);
        if(x<lo)return 0;
        unsigned i=0;
        for(;i<a->count;i++)if(x<a->r[i].end && x+size>a->r[i].lo)break;
        if(i==a->count)return add(a,x,size);
        end=a->r[i].lo;
        if(end<=lo)return 0;
    }
    return 0;
}
/* Read-only feasibility model. Does not update the source or authorize a boot. */
struct placement {int node;uint64_t pos;};
static int plan(void *t,uint64_t *v,struct placement *chosen) {
    int c=fdt_path_offset(t,"/chosen"),m=fdt_path_offset(t,"/memory");
    int r=fdt_path_offset(t,"/reserved-memory"),l,node;
    if(c<0||m<0||r<0)return 1;
    v[10]=prop(t,c,"atag,videolfb-fb_base_l");v[11]=prop(t,c,"atag,videolfb-vramSize");
    v[12]=prop(t,c,"atag,videolfb-islcm_inited");v[13]=prop(t,c,"atag,videolfb-islcmfound");
    /* Rabbit mt6765/videox/mtkfb.c tag_video_lfb is native little endian.
     * Do not fall through to stale individual fields on a malformed tag. */
    const unsigned char *tag=fdt_getprop(t,c,"atag,videolfb",&l);
    if(tag) {
        v[20]=l;
        if(l<21 || l>512 || !memchr(tag+20,0,l-20))return 16;
        uint64_t base;uint32_t found,bytes,rate;
        memcpy(&base,tag,8);memcpy(&found,tag+8,4);
        memcpy(&rate,tag+12,4);memcpy(&bytes,tag+16,4);
        v[10]=base;v[11]=bytes;v[12]=1;v[13]=found;v[21]=rate;
        v[22]=!strcmp((const char*)tag+20,"ili9883_boe_mipi_hd")||
              !strcmp((const char*)tag+20,"ili9883_boe_mipi_hd_lcm_drv");
    }
    if(fdt_address_cells(t,0)!=2||fdt_size_cells(t,0)!=2||fdt_address_cells(t,r)!=2||
       fdt_size_cells(t,r)!=2||!fdt_getprop(t,r,"ranges",&l)||l||fdt_num_mem_rsv(t)!=0)return 2;
    const fdt64_t *bank=fdt_getprop(t,m,"reg",&l);
    if(!bank||l!=16||fdt64_ld(bank)!=0x40000000||fdt64_ld(bank+1)!=0x100000000)return 3;
    struct arena a={0};
    uint64_t rd=prop(t,c,"linux,initrd-start"),end=prop(t,c,"linux,initrd-end");
    if(rd<0x46880000||end>0x140000000||rd>=end||!add(&a,rd,end-rd)||
        !add(&a,0x40080000,0x6800000)||!add(&a,0x47880000,0x200000))return 4;
    int requests[16],count=0;
    fdt_for_each_subnode(node,t,r){
        const char *s=fdt_getprop(t,node,"status",&l);
        if(s && l==9&&!memcmp(s,"disabled",9))continue;
        if(s && !(l==5&&!memcmp(s,"okay",5)) && !(l==3&&!memcmp(s,"ok",3)))return 5;
        const fdt64_t *p=fdt_getprop(t,node,"reg",&l);
        if(!p){
            if(fdt_getprop(t,node,"size",NULL)){
                if(count>=16)return 6;
                requests[count++]=node;
            }else {
                v[16]++;
                const char *name=fdt_get_name(t,node,NULL);
                if(!name||strcmp(name,"zone-movable-cma-memory"))return 7;
            }
            continue;
        }
        if(!l||l%16)return 8;
        for(int i=0;i<l/8;i+=2){
            uint64_t x=fdt64_ld(p+i),z=fdt64_ld(p+i+1);
            if(!add(&a,x,z))return 9;
            v[14]++;
            if(x<0x46880000 && x+z>0x40080000)v[17]++;
            if(x==FB_BASE && z==0x420000)v[18]++;
            else if(x<(FB_BASE+0x420000) && x+z>FB_BASE)return 10;
        }
    }
    for(int i=0;i<count;i++){
        node=requests[i];
        const fdt64_t *p=fdt_getprop(t,node,"alloc-ranges",&l);
        if(p&&l!=16)return 11;
        uint64_t lo=p?fdt64_ld(p):0x40000000,n=p?fdt64_ld(p+1):0x100000000;
        if(lo>UINT64_MAX-n||!place(&a,lo,lo+n,prop(t,node,"size"),prop(t,node,"alignment")))return 12;
        chosen[i]=(struct placement){node,a.r[a.count-1].lo};v[15]++;
    }
    if(rd<(FB_BASE+0x420000) && end>FB_BASE)return 13;
    if(v[17])return 14;
    if(v[0]!=0x40080000||v[1]!=0x47880000||v[3]!=1||v[4]||v[5]!=13000000||
       !v[6]||!v[7]||!v[8]||v[10]!=FB_BASE||v[11]!=0x420000||
       v[12]!=1||v[13]!=1||v[18]!=1||!tag||!v[22])return 15;
    return 0;
}
