#include "join.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
static _Alignas(16) uint8_t pool[0x300000];
static uint32_t reg[0x4000/4];
static const uint8_t ap[]={2,1,1,1,1,2};
static struct soc1_station sta={.local={2,3,4,5,6,7},.wlan=9,.own_mac=1,.queue=1};
static unsigned submitted,permit=1;
static int owned(void *ctx){return ctx==reg;}
static int grant(void *ctx,unsigned ch,const uint8_t *mac){
    assert(ctx==reg && ch==6 && !memcmp(mac,ap,6));return permit;
}
static uint64_t tick(void *ctx){
    assert(ctx==reg);
    if(reg[0x3f8/4]!=submitted) {
        uint32_t *d=(uint32_t *)(pool+0xa0000+16*submitted);
        uint8_t *p=pool+(d[0]-0xbe000000);
        assert(d[1]==(0x40000000u|((unsigned)p[0]<<16)) && !p[1]);
        assert(!memcmp(p+2,(uint8_t[]){14,132,9,204,0,6},6));
        assert(!memcmp(p+36,ap,6) && !memcmp(p+42,sta.local,6) && !memcmp(p+48,ap,6));
        if(!submitted) {
            assert(p[0]==62 && p[8]==11 && p[32]==0xb0 && p[58]==1);
        } else {
            assert(submitted==1 && p[8]==0 && p[32]==0 && p[56]==17);
            assert(!memcmp(p+60,(uint8_t[]){0,3,'R',0,'1',1,2,130,132,48,20},11));
        }
        d[1]|=0x80000000;submitted++;
    }
    return 1;
}
static void inject(struct soc1_axi *a,const uint8_t *m) {
    unsigned slot=(a->raw+1)%256;
    uint32_t *d=(uint32_t *)(pool+0x140000+slot*16);
    uint8_t *p=pool+(d[0]-a->physical);
    p[0]=46;p[2]=1;p[3]=224;p[5]=6;p[6]=24;
    memcpy(p+16,m,30);d[1]=0xc02e0000u;
}
int main(void) {
    struct soc1_tx_queue q;
    struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
        .pdma=reg,.register_bytes=4096,.context=reg,.now=tick,.owned=owned,
        .lpctl=reg+0x3000/4,.data=&q};
    struct soc1_hif h;
    assert(!soc1_axi_prepare(&a,&h) && !soc1_axi_bind(&a));
    assert(!soc1_axi_start_polling(&a,100));
    uint8_t rsn[]={48,20,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,2,0,0};
    struct soc1_frame f={.bytes=67,.mpdu={[0]=128,[34]=17,[36]=0,3,'R',0,'1',1,2,130,132}};
    memcpy(f.mpdu+10,ap,6);memcpy(f.mpdu+16,ap,6);memcpy(f.mpdu+45,rsn,sizeof rsn);
    struct soc1_join j={0};
    for(unsigned i=0;i<67;i++) {
        f.bytes=i;
        assert(soc1_join_begin(&j,&sta,&f,6,rsn,sizeof rsn,100)<0 && !j.phase);
    }
    f.bytes=67;
    rsn[19]=1;
    assert(soc1_join_begin(&j,&sta,&f,6,rsn,sizeof rsn,100)<0);
    rsn[19]=2;
    assert(!soc1_join_begin(&j,&sta,&f,6,rsn,sizeof rsn,100));
    struct soc1_join copy=j;
    permit=0;
    assert(soc1_join_send(&a,&copy,grant)<0 && !submitted);
    permit=1;
    assert(!soc1_join_send(&a,&j,grant) && submitted==1);
    uint8_t response[30]={0xb0,[26]=2};
    memcpy(response+4,sta.local,6);memcpy(response+10,ap,6);memcpy(response+16,ap,6);
    copy=j;
    assert(!soc1_join_reply(&copy,response,30,11,2));
    assert(soc1_join_reply(&copy,response,30,6,100)<0 && copy.phase==JOIN_FAILED);
    copy=j;response[28]=13;
    assert(soc1_join_reply(&copy,response,30,6,2)<0 && copy.status==13);
    response[28]=0;
    inject(&a,response);
    assert(soc1_join_poll(&a,&j,grant)==1 && submitted==2 && j.phase==JOIN_ASSOC);
    response[0]=16;response[24]=17;response[26]=0;response[29]=192;
    copy=j;
    assert(soc1_join_reply(&copy,response,30,6,3)<0 && !copy.station.port);
    response[28]=7;
    inject(&a,response);
    assert(soc1_join_poll(&a,&j,grant)==2 && j.aid==7 && j.phase==JOIN_EAPOL);
    assert(j.station.port==SOC1_AUTHENTICATING && !q.pending);
    int fd[2];
    assert(!pipe(fd) && !fcntl(fd[0],F_SETFL,O_NONBLOCK));
    uint8_t pkt[60]={2,1,1,1,1,2,2,3,4,5,6,7,0x88,0x8e,2,1};
    for(unsigned i=0;i<4;i++) {
        const unsigned idx[]={5,6,12,16};
        pkt[idx[i]]^=1;
        assert(write(fd[1],pkt,sizeof pkt)==sizeof pkt);
        assert(soc1_join_eapol(&a,&j,fd[0],10)==1 && !q.pending);
        pkt[idx[i]]^=1;
    }
    assert(write(fd[1],pkt,sizeof pkt)==sizeof pkt);
    assert(soc1_join_eapol(&a,&j,fd[0],1)<0 && !q.pending);
    reg[0x30c/4]=1;
    assert(!soc1_join_eapol(&a,&j,fd[0],10) && !q.pending);
    reg[0x30c/4]=0;
    assert(soc1_join_eapol(&a,&j,fd[0],10)==1 && q.pending==1);
    assert(!memcmp(pool+0x242000+64,pkt,18) && pool[0x242000+44]==18);
    assert(!soc1_join_eapol(&a,&j,fd[0],10) && q.pending==1);
    close(fd[0]);close(fd[1]);
    puts("PASS EAPOL peer, source, IP, length, deadline, TX backpressure and padding");
    puts("PASS SOC1 TX15/RX0 auth and association, grant loss, RSN downgrade, wrong channel, AP refusal, deadline and AID");
}
