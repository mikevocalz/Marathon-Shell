#include "axi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static _Alignas(16) uint8_t pool[0x300000];
static uint32_t reg[0x4000/4];
static int owner=1;
static int owned(void *ctx){return ctx==reg && owner;}
static uint64_t tick(void *ctx){assert(ctx==reg);return 1;}
static struct soc1_tx_queue q;
static struct soc1_axi bus={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
    .pdma=reg,.register_bytes=4096,.context=reg,.now=tick,.owned=owned,
    .lpctl=reg+0x3000/4,.data=&q};
static struct soc1_station sta={.local={2,3,4,5,6,7},.wlan=9,.own_mac=1,.queue=1};
static uint8_t frame[60]={2,3,4,5,6,7,2,3,4,5,6,7,8,0};
static uint8_t output[1514];
static size_t size;
static int receive(const uint8_t *p,unsigned n) {
    unsigned slot=(bus.raw+1)%256;
    uint32_t *d=(uint32_t *)(pool+0x140000+slot*16);
    assert(d[1]==4096u<<16);
    memcpy(pool+(d[0]-bus.physical),p,n);
    d[1]=0xc0000000u|(n<<16);
    return soc1_rx_frame(&bus,&sta,output,sizeof output,&size);
}
static void done(unsigned i) {
    uint32_t *d=(uint32_t *)(pool+0x241000+i*16);
    assert(d[1]==0x40400000 && d[0]==bus.physical+0x242000+i*1600);
    uint8_t *p=pool+(d[0]-bus.physical);
    assert(!memcmp(p,(uint8_t[]){92,0,8,4,9,144,0,4},8));
    assert(p[32]==i && p[33]==128 && p[44]==60 && p[45]==128);
    assert(p[12]==(sta.port==SOC1_CCMP?2:0) && p[13]==56);
    assert(!memcmp(p+64,frame,60));
    uint32_t ptr;memcpy(&ptr,p+40,4);assert(ptr==d[0]+64);
    d[1]|=0x80000000u;
    reg[0x30c/4]=(i+1)%256;
}
int main(void) {
    struct soc1_hif h;
    assert(!soc1_axi_prepare(&bus,&h) && !soc1_axi_bind(&bus));
    assert(!soc1_axi_start_polling(&bus,100));
    assert(reg[0x300/4]==0xbe241000 && reg[0x304/4]==256);
    assert(soc1_tx_frame(&bus,&sta,frame,60)<0);
    assert(soc1_tx_available(&bus)==1);
    reg[0x30c/4]=1;
    assert(!soc1_tx_available(&bus));
    reg[0x30c/4]=0;
    sta.port=SOC1_AUTHENTICATING;
    assert(soc1_tx_frame(&bus,&sta,frame,60)<0 && !q.pending);
    frame[12]=0x88;frame[13]=0x8e;frame[14]=2;frame[15]=1;
    assert(soc1_tx_frame(&bus,&sta,frame,17)<0);
    assert(soc1_tx_frame(&bus,&sta,frame,60)==1);
    done(0);
    uint8_t packet[142]={142,0,0,0x5e,2,6,0xce,0,9,0};
    memcpy(packet+82,frame,60);
    assert(receive(packet,142)==SOC1_RX_EAPOL && size==60 && !memcmp(frame,output,size));
    sta.port=SOC1_CCMP;
    frame[12]=8;frame[13]=0;
    memcpy(packet+82,frame,60);
    assert(receive(packet,142)==SOC1_RX_DROP && !size);
    packet[9]=0x40;
    for(unsigned i=1;i<256;i++) {
        assert(soc1_tx_frame(&bus,&sta,frame,60)==1);
        done(i);
    }
    assert(q.pending==256 && !soc1_tx_available(&bus) && !soc1_tx_frame(&bus,&sta,frame,60));
    uint8_t pair[]={16,0,2,192,0,0,1,0,0,0,9,0,0,0,9,0};
    assert(soc1_tx_report(&bus,pair,sizeof pair)<0 && q.pending==256 && q.busy[0]);
    pair[12]=1;pair[14]=8;
    assert(soc1_tx_report(&bus,pair,sizeof pair)<0 && q.pending==256);
    pair[14]=9;
    assert(receive(pair,sizeof pair)==SOC1_RX_COMPLETE && q.pending==254);
    for(unsigned i=2;i<512;i++) {
        uint8_t report[]={12,0,1,192,0,0,1,0,(uint8_t)i,0,9,0};
        assert(receive(report,12)==SOC1_RX_COMPLETE);
        if(i<258) {
            assert(soc1_tx_frame(&bus,&sta,frame,60)==1);
            done(i-2);
        }
    }
    assert(!q.pending && !bus.poisoned);
    assert(receive(packet,142)==SOC1_RX_ETHERNET && size==60 && !memcmp(frame,output,size));
    for(unsigned i=1;i<=13;i++) {
        packet[10]=(uint8_t)(1u<<i);packet[11]=(1u<<i)>>8;
        assert(receive(packet,142)==SOC1_RX_DROP && !size);
    }
    packet[10]=packet[11]=0;
    assert(receive(packet,141)==SOC1_RX_DROP && !size);
    owner=0;
    assert(soc1_tx_frame(&bus,&sta,frame,60)<0 && soc1_rx_frame(&bus,&sta,output,sizeof output,&size)<0);
    puts("PASS SOC1 TX0/RX0 Ethernet, EAPOL gating, 512 DMA submissions, token reuse, CCMP status and malformed reports");
}
