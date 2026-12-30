#include "scan.h"
#include <string.h>
/* RX management MPDU with hardware descriptor and FCS already stripped.
 * SSIDs are counted octets. A beacon never establishes network trust. */
static int valid_channel(unsigned ch){
    return (ch>=1 && ch<=14) || (ch>=36 && ch<=64 && !(ch%4)) ||
           (ch>=100 && ch<=144 && !(ch%4)) ||
           (ch>=149 && ch<=165 && ch%4==1);
}
static int make_list(uint16_t bits,struct soc1_channels *list){
    if(!bits || bits>0x3fff) return -1;
    for(unsigned i=0;i<14;i++) if(bits&(1u<<i)) list->channel[list->count++]=i+1;
    return 0;
}
int soc1_validate_channels(const struct soc1_channels *list,uint8_t allowed[256]){
    if(!allowed || !list || !list->count || list->count>64 || list->band5>1) return -1;
    for(unsigned i=0;i<list->count;i++){
        uint8_t ch=list->channel[i];
        if(!valid_channel(ch) || allowed[ch] || (ch>14 && !list->band5)) return -1;
        allowed[ch]=1;
    }
    return 0;
}
static int collect(struct soc1_axi *,const uint8_t *,struct soc1_networks *,struct soc1_frame *);
int soc1_beacon(const uint8_t *p,size_t n,uint8_t channel,struct soc1_ap *out) {
    if(!p || !out || n<36 || n>2304 || (p[0]!=0x80 && p[0]!=0x50) ||
       (p[1]&0x47) || (p[16]&1) || !valid_channel(channel) ||
       !memcmp(p+16,"\0\0\0\0\0\0",6)) return -1;
    struct soc1_ap a={.channel=channel,.rcpi=255,.privacy=(p[34]>>4)&1};
    memcpy(a.mac,p+16,6);
    unsigned seen=0;
    for(size_t i=36;i<n;) {
        if(n-i<2 || p[i+1]>n-i-2) return -1;
        unsigned id=p[i],len=p[i+1];i+=2;
        if(!id) {
            if((seen&1) || len>32) return -1;
            seen|=1;a.length=len;memcpy(a.ssid,p+i,len);
        } else if(id==3) {
            if((seen&2) || len!=1 || p[i]!=channel) return -1;
            seen|=2;
        } else if(id==48) {
            if(a.rsn || len<2 || p[i]!=1 || p[i+1]) return -1;
            a.rsn=1;
        }
        i+=len;
    }
    if(!(seen&1)) return -1;
    *out=a;return 0;
}
static void le(uint8_t *p,unsigned n){p[0]=n;p[1]=n>>8;}
static unsigned get(const uint8_t *p){return p[0]+256u*p[1];}
/* gen4m wsys_cmd_handler_fw.h CMD_SCAN_REQ_V2, PARAM_SSID aligned to 4.
 * This worker owns RX0 and RX1 until completion, before network association.
 * Only listen. No probe requests, associations or channel inference. */
int soc1_discover_channels(struct soc1_startup *s,uint8_t token,const struct soc1_channels *channels,uint64_t end,
                  struct soc1_networks *out,int (*wait_us)(void *,unsigned)) {
    return soc1_discover_frames(s,token,channels,end,out,wait_us,NULL);
}
int soc1_discover_frames(struct soc1_startup *s,uint8_t token,const struct soc1_channels *channels,
                         uint64_t end,struct soc1_networks *out,int (*wait_us)(void *,unsigned),
                         struct soc1_frame frames[32]) {
    uint8_t allowed[256]={0};
    if(!s || s->channel_active || !s->ready || !s->attempted || !s->hif || !s->bus ||
       s->hif->ctx!=s->bus || soc1_validate_channels(channels,allowed) ||
       !s->bus->owned || !s->bus->now || s->bus->poisoned) return -1;
    struct soc1_axi *a=s->bus;
    if((a->data && a->data->pending) || !soc1_axi_owned(a) || a->now(a->context)>=end) return -1;
    struct soc1_networks fresh={0};
    /* Discard RX0 frames predating this request. Do not consume unrelated
       firmware events from another owner or accept a queued stale token. */
    if(soc1_event_pending(a)!=0 || collect(a,allowed,&fresh,NULL)!=0) return -1;
    fresh=(struct soc1_networks){0};
    uint8_t cmd[64+1188]={[3]=128,[5]=160,[7]=2,[36]=3,[37]=160,[38]=1,[42]=3};
    le(cmd,sizeof cmd);le(cmd+32,sizeof cmd-32);cmd[39]=++s->hif->sequence;
    uint8_t *body=cmd+64;
    body[0]=token;body[3]=1;body[7]=1;
    le(body+154,120);le(body+828,120);body[158]=4;
    body[159]=channels->count>32?32:channels->count;
    body[826]=channels->count-body[159];
    for(unsigned i=0;i<channels->count;i++){
        unsigned off=i<32?160+2*i:830+2*(i-32);
        const uint8_t ch=channels->channel[i];
        body[off]=ch>14?2:1;
        body[off+1]=ch;
    }
    if(!soc1_axi_command(a,cmd,sizeof cmd,end)) {
        uint8_t event[2304];
        unsigned replies=0;
        for(unsigned i=0;i<1000000 && replies<32;i++) {
            uint64_t now=a->now(a->context);
            if(now>=end || collect(a,allowed,&fresh,frames)<0) break;
            int pending=soc1_event_pending(a);
            if(pending<0) break;
            if(!pending) {
                if(wait_us && wait_us(a->context,end-now<1000?(unsigned)(end-now):1000)) break;
                continue;
            }
            replies++;
            int n=soc1_axi_event(a,event,sizeof event,end);
            if(n<29 || !soc1_axi_owned(a) || a->now(a->context)>=end) break;
            if(event[20]!=13 || event[28]!=token) continue;
            if(n<48 || get(event)!=(unsigned)n || get(event+16)!=(unsigned)n-16 ||
               (get(event+2)&0xe00f)!=0xe000 || get(event+18)!=0xe000 ||
               event[44]>64 || event[32]>channels->count) break;
            /* Fewer channels than asked is a timeout in firmware, not a lost
             * radio. Keep what was heard, as scnEventScanDone does. */
            if(collect(a,allowed,&fresh,frames)!=0 || !soc1_axi_owned(a) ||
               a->now(a->context)>=end) break;
            if(out) *out=fresh;
            return 0;
        }
    }
    a->poisoned=1;return -1;
}
int soc1_discover(struct soc1_startup *s,uint8_t token,uint16_t channels,uint64_t end,
                  struct soc1_networks *out,int (*wait_us)(void *,unsigned)){
    struct soc1_channels list={0};
    if(make_list(channels,&list)) return -1;
    return soc1_discover_channels(s,token,&list,end,out,wait_us);
}
int soc1_passive(struct soc1_startup *s,uint8_t token,uint16_t channels,uint64_t end) {
    return soc1_discover(s,token,channels,end,NULL,NULL);
}
/* Connac IP set 1 RXD v1. Drain at most one ring per scheduling turn. */
int soc1_collect(struct soc1_axi *a,uint16_t allowed,struct soc1_networks *out) {
    struct soc1_channels list={0};
    uint8_t map[256]={0};
    if(make_list(allowed,&list) || soc1_validate_channels(&list,map)) return -1;
    return collect(a,map,out,NULL);
}
static int collect(struct soc1_axi *a,const uint8_t *allowed,struct soc1_networks *out,struct soc1_frame *frames){
    if(!out || out->count>32) return -1;
    uint8_t p[4096];
    for(int i=0;i<256;i++) {
        int n=soc1_axi_receive(a,p,sizeof p);
        if(n<=0) return n;
        if(n<16) continue;
        unsigned type=get(p+2),len=get(p),ch=p[5];
        if((type&0xe00f)!=0xe001 || len>(unsigned)n || len<16 ||
           (p[6]&0x80) || (get(p+10)&0x9fe) || !allowed[ch]) continue;
        unsigned groups=(type>>9)&15;
        unsigned off=16+((groups&8)?16:0)+((groups&1)?16:0)+
                     ((groups&2)?8:0)+((groups&4)?24:0)+((p[6]&64)?2:0);
        struct soc1_ap ap;
        if(off>len || soc1_beacon(p+off,len-off,ch,&ap)) continue;
        /* Connac 1 RX vector word 3, antenna 0. RCPI 255 is unavailable. */
        if(groups&4){
            unsigned vector=off-((p[6]&64)?2:0)-24;
            if(p[vector+12]<=220) ap.rcpi=p[vector+12];
        }
        unsigned j=0;
        while(j<out->count && memcmp(ap.mac,out->ap[j].mac,6)) j++;
        if(j==32) continue;
        if(j==out->count) out->count++;
        else if(!ap.length && out->ap[j].length) continue;
        out->ap[j]=ap;
        if(frames) {
            frames[j].bytes=(uint16_t)(len-off);
            memcpy(frames[j].mpdu,p+off,len-off);
        }
    }
    return 1;
}
