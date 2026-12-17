#include "download.h"
#include <string.h>
/* Rabbit gen4m cmm_asic_connac.c asicFillInitCmdTxdInfo:
 * 32-byte pending TX descriptor followed by a 32-byte HIF command. */
static void word(uint8_t *p, uint32_t v) {
    for (int i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i));
}
static int packet(struct soc1_hif *h, unsigned cmd, const uint8_t *src, size_t len, uint64_t end) {
    uint8_t tx[64+2048], event[12]={0};
    if (len>2048 || h->now(h->ctx)>=end) return -1;
    memset(tx,0,64);
    word(tx,(uint32_t)(64+len) | (cmd?0x80000000u:0xf8000000u));
    tx[5]=0xa0;
    tx[7]=cmd?2:3;
    word(tx+32,(uint32_t)(32+len));
    tx[36]=(uint8_t)cmd;
    tx[37]=0xa0;
    tx[39]=++h->sequence;
    memcpy(tx+64,src,len);
    if (h->submit(h->ctx,!cmd,tx,len+64,end) || h->now(h->ctx)>=end) return -1;
    if (!cmd) return 0;
    if (h->result(h->ctx,event,sizeof event,end)!=12 || h->now(h->ctx)>=end) return -1;
    return memcmp(event,(uint8_t[]){12,0,0,0xe0,1,h->sequence},6) || event[8] ? -1 : 0;
}
int soc1_download(struct soc1_hif *h, const struct gen4m_region r[3], uint64_t end) {
    const uint32_t address[]={0x57000,0x2010000,0x40100200};
    const uint32_t length[]={0xf50,0x150,0x2590};
    if (!h || !r || !h->submit || !h->result || !h->now) return -1;
    for (unsigned i=0;i<3;i++)
        if (!r[i].source || r[i].address!=address[i] || r[i].length!=length[i] ||
            r[i].mode!=0x8000000fu) return -1;
    for (unsigned i=0;i<3;i++) {
        uint8_t config[12];
        word(config,address[i]); word(config+4,length[i]); word(config+8,r[i].mode);
        if (packet(h,1,config,sizeof config,end)) return -1;
        for (size_t at=0;at<length[i];at+=2048) {
            size_t n=length[i]-at;
            if (packet(h,0,r[i].source+at,n>2048?2048:n,end)) return -1;
        }
    }
    return 0;
}

int soc1_start_n9(struct soc1_hif *h,int delay_calibration,uint64_t end) {
    if (!h || !h->submit || !h->result || !h->now ||
        (delay_calibration!=0 && delay_calibration!=1)) return -1;
    uint8_t start[8]={0};
    if (delay_calibration) start[0]=2;
    return packet(h,2,start,sizeof start,end);
}
