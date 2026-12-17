#include "capability.h"
#include <string.h>
/* Rabbit gen4m, connac.c (IP set 1), wlanQueryNicCapabilityV2,
 * asicFillCmdTxdInfo and nic_cmd_event.h. All lengths are little endian. */
static unsigned get16(const uint8_t *p) {return p[0]|((unsigned)p[1]<<8);}
static uint32_t get32(const uint8_t *p) {return get16(p)|((uint32_t)get16(p+2)<<16);}
int soc1_parse_caps(const uint8_t *p,size_t n,uint8_t seq,struct soc1_caps *out) {
    if(!p || !out || n<32 || n>2304 || get16(p)!=n ||
       (get16(p+2)&0xe00f)!=0xe000 || get16(p+16)!=n-16 ||
       get16(p+18)!=0xe000 || p[20]!=0xec || p[21]!=seq) return -1;
    struct soc1_caps c={0};
    unsigned count=get16(p+28),seen=0;
    p+=32; n-=32;
    if(count>n/8) return -1;
    for(unsigned i=0;i<count;i++) {
        if(n<8) return -1;
        uint32_t tag=get32(p),len=get32(p+4);
        n-=8; p+=8;
        if(len>n) return -1;
        if(tag>=5 && tag<=8) {
            unsigned bit=1u<<(tag-5);
            if(seen&bit) return -1;
            seen|=bit;
        }
        switch(tag) {
        case 5:
            if(len<20 || !get16(p) || get16(p)==65535) return -1;
            c.chip=get16(p); break;
        case 6:
            if(len<24) return -1;
            c.firmware=get16(p); c.build=get16(p+2); break;
        case 7:
            if(len<8 || (p[0]&1) || !memcmp(p,(uint8_t[6]){0},6)) return -1;
            memcpy(c.mac,p,6); break;
        case 8:
            if(len<12 || p[0]>1 || p[1]>1 || p[2]>1 || p[3]>4 || !p[4] || p[4]>2) return -1;
            c.ht=p[0]; c.vht=p[1]; c.band5=p[2]; c.bw=p[3]; c.streams=p[4]; break;
        }
        n-=len; p+=len;
    }
    if(n || seen!=15) return -1;
    *out=c;
    return 0;
}
int soc1_query_caps(struct soc1_startup *s,struct soc1_caps *out,uint64_t end) {
    if(!s || !s->ready || !s->attempted || !s->bus || !s->hif ||
       s->hif->ctx!=s->bus || !out || !s->bus->now || !s->bus->owned ||
       s->bus->poisoned || s->bus->now(s->bus->context)>=end) return -1;
    struct soc1_axi *a=s->bus;
    uint8_t cmd[64]={[0]=64,[3]=0x80,[5]=0xa0,[7]=2,[32]=32,[36]=0x8a,
                     [37]=0xa0,[39]=++s->hif->sequence,[42]=3};
    uint8_t event[2304];
    if(!soc1_axi_command(a,cmd,sizeof cmd,end)) {
        for(unsigned i=0;i<16;i++) {
            int n=soc1_axi_event(a,event,sizeof event,end);
            if(n<28 || a->now(a->context)>=end || a->owned(a->context)!=1) break;
            if(event[20]!=0xec || event[21]!=cmd[39]) continue;
            if(!soc1_parse_caps(event,(size_t)n,cmd[39],out)) return 0;
            break;
        }
    }
    a->poisoned=1;
    return -1;
}
