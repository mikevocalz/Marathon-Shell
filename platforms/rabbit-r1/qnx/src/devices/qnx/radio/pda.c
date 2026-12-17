#include "pda.h"
#include <string.h>
static void put32(uint8_t *p, uint32_t number) {
    for(unsigned i=0;i<4;++i) p[i]=(uint8_t)(number>>(8*i));
}
static int transmit(const struct wmt_link *l,const uint8_t *p,size_t n,int raw,uint64_t end) {
    return l->now(l->context)<end && l->send(l->context,p,n,raw,end)==(int)n;
}
int send_soc1_patch(const struct wmt_link *l, const struct firmware_blob *file, uint64_t end) {
    struct r1_patch patch;
    if(!l || !l->now || !l->send || !l->receive || !file ||
       r1_wmt_patch(3,file->bytes,file->size,&patch)) return -1;
    /* MT6765 selects PDA and strips the 28-byte header and 2-byte checksum.
     * The digest of the complete file is pinned before the loader runs. */
    const size_t size=file->size-30;
    uint8_t config[21]={1,1,17,0,0,[17]=47,2,2,0};
    memcpy(config+5,patch.address,4);
    put32(config+9,(uint32_t)size);
    if(!transmit(l,config,sizeof config,0,end))return -2;
    const uint8_t ok[5]={2,1,1,0,0};
    uint8_t response[5]={0};
    if(l->now(l->context)>=end || l->receive(l->context,response,5,end)!=5 ||
       memcmp(response,ok,5))return -3;
    uint8_t header[12]={0};
    put32(header,(uint32_t)size+sizeof header);
    if(!transmit(l,header,sizeof header,1,end))return -4;
    for(size_t offset=0;offset<size;offset+=1000) {
        size_t count=size-offset;
        if(!transmit(l,file->bytes+30+offset,count<1000?count:1000,1,end))return -5;
    }
    return l->now(l->context)<end?0:-6;
}
