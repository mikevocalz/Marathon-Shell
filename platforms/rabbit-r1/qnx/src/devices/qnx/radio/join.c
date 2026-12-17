#include "join.h"
#include <string.h>
#include <errno.h>
#include <unistd.h>

/* Infrastructure station, open-system 802.11 authentication followed by
 * WPA2-PSK/CCMP. Only public association IEs cross this boundary. */
static unsigned word(const uint8_t *p) { return p[0]+256u*p[1]; }
static int suite(const uint8_t *p,unsigned id) {
    return !p[0] && p[1]==15 && p[2]==172 && p[3]==id;
}
static int rsn(const uint8_t *p,size_t n,int selection) {
    if(n<18 || word(p)!=1 || !suite(p+2,4)) return 0;
    p+=6;n-=6;
    for(unsigned i=0;i<2;i++) {
        if(n<2) return 0;
        unsigned count=word(p);
        p+=2;n-=2;
        if(!count || count>n/4 || (selection && count!=1)) return 0;
        int found=0;
        for(unsigned j=0;j<count;j++,p+=4,n-=4) found|=suite(p,i?2:4);
        if(!found) return 0;
    }
    /* No management frame protection or cached PMKIDs in this path. */
    if(!n) return 1;
    if(n<2 || (word(p)&(selection?0xc3:0x43))) return 0;
    if(n==2) return 1;
    return !selection && (n==4 || n==8) && !word(p+2);
}
static void header(uint8_t *p,const struct soc1_join *j,uint8_t subtype) {
    memset(p,0,24);p[0]=subtype;
    memcpy(p+4,j->ap.mac,6);
    memcpy(p+10,j->station.local,6);
    memcpy(p+16,j->ap.mac,6);
}
static int rate_ok(unsigned r,int five) {
    switch(r&127) {
    case 2: case 4: case 11: case 22: return !five;
    case 12: case 18: case 24: case 36: case 48: case 72: case 96: case 108: return 1;
    default: return 0;
    }
}
int soc1_join_begin(struct soc1_join *j,const struct soc1_station *sta,
                    const struct soc1_frame *f,uint8_t ch,const uint8_t *ie,size_t n,uint64_t end) {
    if(!j || j->phase!=JOIN_IDLE || !sta || sta->port!=SOC1_CLOSED ||
       (sta->local[0]&1) || !memcmp(sta->local,(uint8_t[6]){0},6) ||
       sta->wlan==255 || sta->own_mac>=64 || sta->queue>=32 ||
       !f || f->bytes>sizeof f->mpdu || !end || !ie || n<2 || n>24 ||
       ie[0]!=48 || ie[1]!=n-2 || !rsn(ie+2,n-2,1)) return -1;
    struct soc1_join next={.station=*sta,.deadline=end,.phase=JOIN_AUTH};
    const uint8_t *m=f->mpdu;
    if(soc1_beacon(m,f->bytes,ch,&next.ap) || !next.ap.length || !next.ap.rsn ||
       (m[34]&19)!=17 || memcmp(m+10,next.ap.mac,6) || !memcmp(sta->local,next.ap.mac,6))
        return -1;
    uint8_t rates[12];
    unsigned nr=0,seen=0;
    for(size_t pos=36;pos<f->bytes;) {
        unsigned id=m[pos],len=m[pos+1];
        const uint8_t *data=m+pos+2;
        pos+=len+2; /* soc1_beacon already validated all IE bounds */
        if(id==48 && !rsn(data,len,0)) return -1;
        if(id!=1 && id!=50) continue;
        unsigned flag=id==1?1:2;
        if((seen&flag) || !len || (id==1 && len>8)) return -1;
        seen|=flag;
        for(unsigned i=0;i<len;i++) {
            if(!rate_ok(data[i],ch>14)) {
                if(data[i]&128) return -1;
                continue;
            }
            if(nr==sizeof rates) return -1;
            rates[nr++]=data[i];
        }
    }
    if(!(seen&1) || !nr) return -1;
    uint8_t *p=next.request;
    header(p,&next,0);
    p[24]=17|(m[34]&32);p[25]=m[35]&4;
    p[26]=10; /* listen interval in beacon periods */
    size_t at=28;
    p[at++]=0;p[at++]=next.ap.length;
    memcpy(p+at,next.ap.ssid,next.ap.length);at+=next.ap.length;
    for(unsigned i=0;i<nr;i+=8) {
        unsigned take=nr-i>8?8:nr-i;
        p[at++]=i?50:1;p[at++]=take;
        memcpy(p+at,rates+i,take);at+=take;
    }
    memcpy(p+at,ie,n);next.bytes=at+n;
    *j=next;
    return 0;
}
static int failed(struct soc1_join *j) {
    j->phase=JOIN_FAILED;j->station.port=SOC1_CLOSED;j->aid=0;return -1;
}
int soc1_join_reply(struct soc1_join *j,const uint8_t *p,size_t n,uint8_t ch,uint64_t now) {
    if(!j || (j->phase!=JOIN_AUTH && j->phase!=JOIN_ASSOC)) return -1;
    if(now>=j->deadline) return failed(j);
    if(!p || n<24 || n>2304 || ch!=j->ap.channel || (p[1]&~8u) || (p[22]&15) ||
       memcmp(p+4,j->station.local,6) || memcmp(p+10,j->ap.mac,6) ||
       memcmp(p+16,j->ap.mac,6)) return 0;
    if((p[0]==0xc0 || p[0]==0xa0) && n>=26) return failed(j);
    if(n<30) return 0;
    if(j->phase==JOIN_AUTH) {
        if(p[0]!=0xb0 || word(p+24) || word(p+26)!=2) return 0;
        j->status=word(p+28);
        if(j->status) return failed(j);
        j->phase=JOIN_ASSOC;
        return 1;
    }
    if(p[0]!=0x10) return 0;
    j->status=word(p+26);
    unsigned aid=word(p+28)&0x3fff;
    if(j->status || (p[24]&19)!=17 || !aid || aid>2007) return failed(j);
    for(size_t i=30;i<n;) {
        if(n-i<2 || p[i+1]>n-i-2) return failed(j);
        i+=2+p[i+1];
    }
    j->aid=aid;j->phase=JOIN_EAPOL;j->station.port=SOC1_AUTHENTICATING;
    return 2;
}
int soc1_join_send(struct soc1_axi *a,struct soc1_join *j,
                   int (*granted)(void *,unsigned,const uint8_t *)) {
    if(!a || !j || !granted || !a->data || !a->now ||
       (j->phase!=JOIN_AUTH && j->phase!=JOIN_ASSOC)) return -1;
    if(a->data->pending || a->now(a->context)>=j->deadline ||
       granted(a->context,j->ap.channel,j->ap.mac)!=1) return failed(j);
    uint8_t auth[30]={0};
    header(auth,j,0xb0);auth[26]=1;
    int first=j->phase==JOIN_AUTH;
    if(j->bytes>sizeof j->request ||
       soc1_tx_management(a,&j->station,first?auth:j->request,first?sizeof auth:j->bytes,j->deadline))
        return failed(j);
    return 0;
}
int soc1_join_poll(struct soc1_axi *a,struct soc1_join *j,
                   int (*granted)(void *,unsigned,const uint8_t *)) {
    if(!a || !j || !a->now || !granted ||
       (j->phase!=JOIN_AUTH && j->phase!=JOIN_ASSOC)) return -1;
    if(a->now(a->context)>=j->deadline ||
       granted(a->context,j->ap.channel,j->ap.mac)!=1) return failed(j);
    uint8_t record[4096];
    int n=soc1_axi_receive(a,record,sizeof record);
    if(n<0) return failed(j);
    if(n<16 || (word(record+2)&0xe00f)!=0xe001 || (record[6]&128) ||
       (word(record+10)&0xffe)) return 0;
    unsigned groups=(record[3]>>1)&15;
    unsigned off=16+((groups&8)?16:0)+((groups&1)?16:0)+
                 ((groups&2)?8:0)+((groups&4)?24:0)+((record[6]&64)?2:0);
    unsigned len=word(record);
    if(len>(unsigned)n || off>len) return 0;
    int result=soc1_join_reply(j,record+off,len-off,record[5],a->now(a->context));
    if(result==1 && soc1_join_send(a,j,granted)) return -1;
    return result;
}

/* Keep the supplicant's raw socket on wlan0. Do not forward IP, redirected
 * frames, or another AP's handshake while the data port is closed. */
static int eapol_size(const uint8_t *p,size_t n) {
    if(n<18 || n>1514 || p[12]!=0x88 || p[13]!=0x8e || !p[14] || p[14]>3) return 0;
    unsigned bytes=18u+256u*p[16]+p[17];
    return bytes<=n?(int)bytes:0;
}
int soc1_join_eapol(struct soc1_axi *a,const struct soc1_join *j,int fd,uint64_t until) {
    if(fd<0 || !a || !a->now || !a->data || !soc1_axi_owned(a) || a->poisoned ||
       !j || j->phase!=JOIN_EAPOL || j->station.port!=SOC1_AUTHENTICATING ||
       !j->aid || j->aid>2007 || !j->ap.channel || (j->ap.mac[0]&1) ||
       !memcmp(j->ap.mac,(uint8_t[6]){0},6) || !memcmp(j->ap.mac,j->station.local,6) ||
       a->now(a->context)>=until) return -1;
    uint8_t p[1518];
    size_t n;
    int rc=soc1_rx_frame(a,&j->station,p,sizeof p,&n);
    if(rc<0) return -1;
    int rx_bytes=rc==SOC1_RX_EAPOL?eapol_size(p,n):0;
    if(rx_bytes && !memcmp(p,j->station.local,6) &&
       !memcmp(p+6,j->ap.mac,6)) {
        if(a->now(a->context)>=until || write(fd,p,rx_bytes)!=rx_bytes) return -1;
    }
    /* Leave the packet in io-sock until a TX slot is available. No
     * user-space handshake queue can survive a channel or peer change. */
    int available=soc1_tx_available(a);
    if(available<0) return -1;
    if(!available) return rc!=SOC1_RX_EMPTY;
    ssize_t count=read(fd,p,sizeof p);
    if(count<0 && (errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK))
        return rc!=SOC1_RX_EMPTY;
    if(count<=0) return -1;
    int bytes=eapol_size(p,(size_t)count);
    if(!bytes || memcmp(p,j->ap.mac,6) || memcmp(p+6,j->station.local,6)) return 1;
    if(a->now(a->context)>=until || soc1_tx_frame(a,&j->station,p,bytes)!=1) return -1;
    return 1;
}
