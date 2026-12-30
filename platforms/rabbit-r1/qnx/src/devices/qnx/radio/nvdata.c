#include "nvdata.h"
#include <string.h>
struct fs {
    const struct r1_media *disk;
    uint32_t first,sectors,blocks,per_group,inodes,desc,inode_size,budget;
    uint8_t block[4096];
};
static unsigned u16(const uint8_t *p) { return p[0]|(unsigned)p[1]<<8; }
static uint32_t u32(const uint8_t *p) { return u16(p)|(uint32_t)u16(p+2)<<16; }
static int block(struct fs *f,uint32_t n) {
    if(n>=f->blocks || f->budget<8) return -1;
    f->budget-=8;
    for(unsigned i=0;i<8;i++)
        if(!f->disk->read(f->disk->context,f->first+n*8+i,f->block+i*512)) return -1;
    return 0;
}
static int inode(struct fs *f,unsigned number,uint8_t *out) {
    if(!number || number>f->inodes) return -1;
    uint64_t group=(number-1)/f->per_group, offset=group*f->desc;
    if(offset/4096>=f->blocks-1 || block(f,1+offset/4096)) return -1;
    const uint8_t *gd=f->block+offset%4096;
    uint32_t table=u32(gd+8);
    if(!table || (f->desc==64 && u32(gd+40))) return -1;
    offset=(uint64_t)((number-1)%f->per_group)*f->inode_size;
    if(table>=f->blocks || offset/4096>=f->blocks-table || block(f,table+offset/4096)) return -1;
    memcpy(out,f->block+offset%4096,128);
    return 0;
}
/* The small factory records fit inline extent roots. Reject holes,
 * unwritten extents, external trees, symlinks and encrypted entries. */
static int file_block(struct fs *f,const uint8_t *ino,unsigned logical) {
    const uint8_t *h=ino+40;
    if(!(u32(ino+32)&0x80000) || (u32(ino+32)&0x10000800) ||
       u16(h)!=0xf30a || u16(h+6) || u16(h+4)!=4 || u16(h+2)>4) return -1;
    unsigned end=0,physical=0;
    for(unsigned j=0;j<u16(h+2);j++) {
        const uint8_t *e=h+12+12*j;
        uint32_t base=u32(e),len=u16(e+4),addr=u32(e+8);
        if(base!=end || !len || len>32768 || u16(e+6) || !addr ||
           addr>=f->blocks || len>f->blocks-addr) return -1;
        if(logical>=base && logical-base<len) physical=addr+(logical-base);
        end+=len;
    }
    return physical ? block(f,physical) : -1;
}
static unsigned lookup(struct fs *f,const uint8_t *dir,const char *name) {
    uint32_t size=u32(dir+4);
    if((u16(dir)&0xf000)!=0x4000 || u32(dir+108) || !size || size%4096 || size>65536) return 0;
    unsigned found=0;
    for(unsigned b=0;b<size/4096;b++) {
        if(file_block(f,dir,b)) return 0;
        for(unsigned off=0;off<4096;) {
            if(4096-off<8) return 0;
            const uint8_t *entry=f->block+off;
            unsigned len=u16(entry+4);
            if(len<8 || (len&3) || len>4096-off || entry[6]>len-8) return 0;
            if(u32(entry) && entry[6]==strlen(name) && !memcmp(entry+8,name,entry[6])) {
                if(found) return 0;
                found=u32(entry);
            }
            off+=len;
        }
    }
    return found;
}
/* Leave one record from APCFG/APRDEB in f->block. The smallest and largest
 * sizes accepted belong to the caller. */
static int record(struct fs *f,const struct r1_media *disk,uint32_t start,uint32_t count,
                  const char *name,uint32_t least,uint32_t most) {
    if(!disk || !disk->read || !start || start>=disk->sectors || count<128 ||
       count>disk->sectors-start) return -1;
    *f=(struct fs){.disk=disk,.first=start,.sectors=count,.blocks=count/8,.budget=512};
    if(block(f,0)) return -1;
    const uint8_t *sb=f->block+1024;
    uint32_t flags=u32(sb+96);
    if(u16(sb+56)!=0xef53 || u32(sb+24)!=2 || u32(sb+20) ||
       (flags&~0x2c2u) || !(flags&0x40) || (u32(sb+100)&0x200) ||
       (flags&128 && u32(sb+336)) || !u16(sb+58) || (u16(sb+58)&2)) return -1;
    f->blocks=u32(sb+4); f->inodes=u32(sb); f->per_group=u32(sb+40);
    f->inode_size=u16(sb+88); f->desc=flags&128 ? u16(sb+254) : 32;
    if(f->blocks<16 || f->blocks>count/8 || !f->per_group || (f->desc!=32 && f->desc!=64) ||
       (f->inode_size!=128 && f->inode_size!=256 && f->inode_size!=512)) return -1;
    const char *path[]={"APCFG","APRDEB",name};
    uint8_t ino[128];
    if(inode(f,2,ino)) return -1;
    for(unsigned i=0;i<3;i++) {
        unsigned next=lookup(f,ino,path[i]);
        if(!next || inode(f,next,ino)) return -1;
    }
    return (u16(ino)&0xf000)!=0x8000 || u32(ino+4)<least || u32(ino+4)>most ||
           u32(ino+108) || file_block(f,ino,0) ? -1 : 0;
}
static void forget(struct fs *f) {
    volatile uint8_t *clear=f->block;
    for(unsigned i=0;i<sizeof f->block;i++) clear[i]=0;
}
int soc1_nvdata(const struct r1_media *disk,uint32_t start,uint32_t count,struct r1_calibration *out) {
    if(!out) return -1;
    memset(out,0,sizeof *out);
    struct fs f;
    if(record(&f,disk,start,count,"WIFI",sizeof out->bytes,sizeof out->bytes)) return -1;
    int rc=r1_calibration_copy(out,f.block,sizeof out->bytes);
    forget(&f);
    return rc;
}
int soc1_nvdata_bluetooth(const struct r1_media *disk,uint32_t start,uint32_t count,uint8_t out[6]) {
    if(!out) return -1;
    memset(out,0,6);
    struct fs f;
    if(record(&f,disk,start,count,"BT_Addr",6,4096)) return -1;
    memcpy(out,f.block,6);
    forget(&f);
    return 0;
}
