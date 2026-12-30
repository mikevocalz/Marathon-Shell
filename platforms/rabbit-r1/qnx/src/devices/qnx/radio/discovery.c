#include "discovery.h"
#include <string.h>

enum { HEADER=64, DOMAIN=0x0f, NVRAM=0x48, NO_IR=2, DISABLED=1, RECORD=2048 };

static void put16(uint8_t *p,unsigned n) {
    p[0]=(uint8_t)n;
    p[1]=(uint8_t)(n>>8);
}
static void clear_packet(uint8_t *p,size_t n) {
    volatile uint8_t *bytes=p;
    while(n--) *bytes++=0;
}
static int set_command(struct soc1_discovery *d,uint8_t *p,size_t bytes,
                       unsigned id,uint64_t end) {
    memset(p,0,HEADER);
    put16(p,bytes);
    p[3]=0x80; p[5]=0xa0; p[7]=2;
    put16(p+32,bytes-32);
    p[36]=(uint8_t)id; p[37]=0xa0; p[38]=1;
    p[39]=++d->hif.sequence; p[42]=3;
    return soc1_axi_command(d->radio.bus,p,bytes,end);
}
int soc1_policy_valid(const struct soc1_policy *p) {
    uint8_t seen[256]={0};
    if(!p || soc1_validate_channels(&p->channels,seen)) return 0;
    for(unsigned i=0;i<2;i++)
        if(p->country[i]<'A' || p->country[i]>'Z') return 0;
    for(unsigned i=0;i<p->channels.count;i++)
        if(p->flags[i]&DISABLED) return 0;
    return 1;
}

/* Rabbit gen4m rlmDomainSendDomainInfoCmd_V2 and wlanLoadManufactureData.
 * Hardware capabilities may remove channels, but cannot authorize new ones.
 * Domain V2 is ordered 2.4 GHz then 5 GHz, with 8 bytes per frequency. */
static int configure(struct soc1_discovery *d,const struct soc1_policy *p,
                     const struct r1_calibration *cal,uint64_t end) {
    uint8_t packet[HEADER+RECORD]={0};
    uint8_t *body=packet+HEADER;
    const struct soc1_caps *caps=&d->scanner.caps;
    struct soc1_channels region={0};
    int five=caps->band5 && cal->bytes[197] && cal->bytes[240];
    memcpy(body,p->country,2);
    for(unsigned band=0;band<=1;band++) {
        if(band && !five) break;
        for(unsigned i=0;i<p->channels.count;i++) {
            uint8_t ch=p->channels.channel[i];
            if((ch>14)!=band) continue;
            uint8_t *entry=body+12+region.count*8;
            uint32_t flags=p->flags[i]|NO_IR;
            put16(entry,ch);
            put16(entry+4,flags);
            put16(entry+6,flags>>16);
            body[8+band]++;
            region.channel[region.count++]=ch;
            if(band) region.band5=1;
        }
    }
    if(!region.count || set_command(d,packet,HEADER+12+8*region.count,DOMAIN,end))
        return -1;
    /* The two trailing filesystem bytes are outside WIFI_CFG_PARAM_STRUCT.
     * Copy the chip-reported identity only to this transient command. */
    memcpy(body,cal->bytes,RECORD);
    memcpy(body+4,caps->mac,6);
    memcpy(body+10,p->country,2);
    body[240]=region.band5;
    int rc=set_command(d,packet,sizeof packet,NVRAM,end);
    clear_packet(packet,sizeof packet);
    if(rc) return -1;
    d->scanner.region=region;
    return 0;
}

/* Gen4m asicLowPowerOwnClear and halSetDriverOwn. The external grant
 * covers clock/reset and MMIO. LPCTL independently arbitrates with N9.
 * This is the only HIF register we may touch before firmware yields. */
static int driver_own(struct soc1_axi *a,volatile uint32_t *wifi,
                      int (*delay)(void *,unsigned),uint64_t end) {
    volatile uint32_t *lp=wifi+0x7000/4;
    if(a->now(a->context)>=end || a->owned(a->context)!=1) return -1;
    uint32_t before=*lp;
    if(before==UINT32_MAX) return -1;
    if(before&1u) *lp=2u;
    for(unsigned i=0;i<1000;i++) {
        if(a->now(a->context)>=end || a->owned(a->context)!=1) break;
        uint32_t status=*lp;
        if(status==UINT32_MAX) break;
        if(!(status&1u)) {
            a->lpctl=lp;
            return 0;
        }
        if(delay(a->context,1000)) break;
    }
    return -1;
}

static int activate(struct soc1_discovery *d,struct soc1_channel *c,int on,uint64_t end) {
    uint8_t p[HEADER+12]={0};
    p[HEADER+1]=on;p[HEADER+3]=c->own_mac;
    memcpy(p+HEADER+4,d->scanner.caps.mac,6);
    p[HEADER+10]=c->bmc;
    return set_command(d,p,sizeof p,0x11,end);
}

/* Rabbit gen4m connac_bus_info maps both data indices to ring 0.
 * asicPcieDmaShdlInit uses the same scheduler aperture on AXI and PCIe.
 * Group 15 belongs to firmware. Leave it and Q_MAP1..3 untouched. */
enum { SCHED=0x6000/4, REFILL=0x10/4, PACKET=0x1c/4, GROUP=0x20/4,
       MAP=0xd0/4, STATUS=0x100/4 };
static int idle(struct soc1_axi *a,uint64_t end) {
    return a->now(a->context)<end && soc1_axi_owned(a) &&
           !(a->pdma[0x208/4]&15u);
}
static int schedule(struct soc1_axi *a,volatile uint32_t *wifi,uint64_t end) {
    volatile uint32_t *regs=wifi+SCHED;
    if(!idle(a,end)) return -1;
    uint32_t previous=regs[PACKET];
    if(previous==UINT32_MAX || regs[STATUS]==UINT32_MAX) return -1;
    /* PLE uses one page. PSE accepts 24 pages of 128 bytes. */
    uint32_t packet=(previous&0xf000f000u)|0x00180001u;
    if(!idle(a,end)) return -1;
    regs[PACKET]=packet;
    if(!idle(a,end) || regs[PACKET]!=packet) return -1;
    regs[REFILL]=0xfffe0000u;
    if(!idle(a,end) || regs[REFILL]!=0xfffe0000u || regs[STATUS]==UINT32_MAX)
        return -1;
    for(unsigned i=0;i<15;i++) {
        if(!idle(a,end)) return -1;
        regs[GROUP+i]=i?0:0x0fff0003u;
    }
    if(!idle(a,end)) return -1;
    regs[MAP]=0;
    if(!idle(a,end) || regs[MAP] || regs[PACKET]!=packet ||
       regs[REFILL]!=0xfffe0000u) return -1;
    for(unsigned i=0;i<15;i++)
        if(!idle(a,end) || regs[GROUP+i]!=(i?0:0x0fff0003u)) return -1;
    return 0;
}

int soc1_start_discovery(struct soc1_discovery *d,struct soc1_axi *a,
                         volatile uint32_t *wifi,size_t size,
                         const struct soc1_image *image,const struct soc1_policy *p,
                         int (*authorize)(void *,uint64_t),int (*wait_us)(void *,unsigned),
                         uint64_t end) {
    struct r1_calibration cal;
    if(!d || d->attempted || !soc1_axi_valid(a) || a->lpctl || !wifi ||
       size!=0x100000 || a->pdma!=wifi+0x4000/4 || !authorize || !wait_us ||
       !image || !soc1_policy_valid(p) || !soc1_axi_owned(a) ||
       a->now(a->context)>=end ||
       r1_calibration_copy(&cal,image->calibration.bytes,sizeof cal.bytes)) return -1;
    *d=(struct soc1_discovery){.attempted=1};
    d->radio=(struct soc1_startup){.bus=a,.hif=&d->hif,.wifi=wifi,.bytes=size};
    int rc=-1;
    if(driver_own(a,wifi,wait_us,end) || soc1_axi_prepare(a,&d->hif) ||
       soc1_axi_bind(a) || schedule(a,wifi,end) || !soc1_axi_owned(a) ||
       a->now(a->context)>=end || authorize(a->context,end) || soc1_axi_start_polling(a,end) ||
       soc1_boot_n9(&d->radio,image->n9,0,end) ||
       soc1_query_caps(&d->radio,&d->scanner.caps,end) ||
       configure(d,p,&cal,end) || !soc1_axi_owned(a) || a->now(a->context)>=end)
        goto done;
    /* Domain and NVRAM SETs do not request events. A fresh, sequenced
     * query verifies liveness and identity, not RF calibration success. */
    struct soc1_caps check;
    const struct soc1_caps *first=&d->scanner.caps;
    if(soc1_query_caps(&d->radio,&check,end) || check.chip!=first->chip ||
       check.firmware!=first->firmware || check.build!=first->build ||
       memcmp(check.mac,first->mac,sizeof check.mac) ||
       (d->scanner.region.band5 && !check.band5)) goto done;
    d->policy=*p;
    d->scanner.caps=check;
    /* A scan request names BSS 0. Gen4m's ais_fsm.c activates it before
     * every scan. NO_IR above still keeps every channel listen-only. */
    struct soc1_channel station={0};
    if(activate(d,&station,1,end)) goto done;
    d->scanner.wait_us=wait_us;
    d->scanner.radio=&d->radio;
    rc=0;
done:
    clear_packet(cal.bytes,sizeof cal.bytes);
    if(rc) {
        a->poisoned=1;
        d->radio.ready=0;
        d->scanner=(struct scan_worker){0};
    }
    return rc;
}

/* Rabbit gen4m nicActivateNetwork, cnmChMngrRequestPrivilege and
 * EVENT_CH_PRIVILEGE. Keep every other frequency passive. A channel
 * grant permits scheduling only. It never establishes a peer or a key. */
static int channel_domain(struct soc1_discovery *d,unsigned selected,uint64_t end) {
    uint8_t packet[HEADER+12+8*64]={0};
    uint8_t *body=packet+HEADER;
    const struct soc1_channels *r=&d->scanner.region;
    const struct soc1_policy *p=&d->policy;
    uint8_t map[256]={0};
    if(!soc1_policy_valid(p) || soc1_validate_channels(r,map) ||
       (selected && !map[selected])) return -1;
    memcpy(body,p->country,2);
    for(unsigned i=0;i<r->count;i++) {
        unsigned ch=r->channel[i],j=0;
        while(j<p->channels.count && p->channels.channel[j]!=ch) j++;
        if(j==p->channels.count || (ch==selected && p->flags[j])) return -1;
        uint32_t flags=p->flags[j]|(ch==selected?0:NO_IR);
        uint8_t *entry=body+12+8*i;
        put16(entry,ch);put16(entry+4,flags);put16(entry+6,flags>>16);
        body[8+(ch>14)]++;
    }
    return set_command(d,packet,HEADER+12+8*r->count,DOMAIN,end);
}
static int request_channel(struct soc1_discovery *d,struct soc1_channel *c,
                           unsigned ms,uint64_t end) {
    uint8_t p[HEADER+24]={0},*b=p+HEADER;
    b[1]=c->token;b[2]=!ms;
    if(ms) {
        b[3]=c->number;b[5]=c->number>14?2:1;
        put16(b+12,ms);
    }
    return set_command(d,p,sizeof p,0x1c,end);
}
int soc1_release_channel(struct soc1_discovery *d,struct soc1_channel *c,uint64_t end) {
    if(!d || !c || d->channel!=c || !d->radio.bus) return -1;
    struct soc1_axi *a=d->radio.bus;
    c->until=0;
    if(a->poisoned || !soc1_axi_owned(a) || a->now(a->context)>=end ||
       (a->data && a->data->pending) ||
       (c->requested && request_channel(d,c,0,end)) ||
       (c->active && activate(d,c,0,end)) || channel_domain(d,0,end) ||
       activate(d,&(struct soc1_channel){0},1,end)) {
        a->poisoned=1;
        return -1;
    }
    d->channel=NULL;d->radio.channel_active=0;
    *c=(struct soc1_channel){0};
    return 0;
}
static unsigned read16(const uint8_t *p) {return p[0]+256u*p[1];}
int soc1_acquire_channel(struct soc1_discovery *d,struct soc1_channel *c,uint8_t ch,
                         uint8_t own,uint8_t bmc,uint64_t end) {
    if(!d || !c || d->channel || !d->radio.ready || d->scanner.radio!=&d->radio ||
       !d->radio.bus || d->radio.hif!=&d->hif || !d->scanner.wait_us ||
       !ch || own>=64 || bmc==255 || (d->scanner.caps.mac[0]&1) ||
       !memcmp(d->scanner.caps.mac,(uint8_t[6]){0},6)) return -1;
    struct soc1_axi *a=d->radio.bus;
    if(!a->data || a->data->pending || !a->now || d->hif.ctx!=a ||
       soc1_event_pending(a)!=0) return -1;
    uint64_t start=a->now(a->context);
    if(start>=end || end-start<2000 || channel_domain(d,ch,end)) return -1;
    unsigned ms=end-start>4000000?4000:(unsigned)((end-start)/1000);
    *c=(struct soc1_channel){.number=ch,.token=++d->next_channel_token,.own_mac=own,.bmc=bmc};
    d->channel=c;d->radio.channel_active=1;
    if(activate(d,c,1,end)) goto fail;
    c->active=1;
    if(request_channel(d,c,ms,end)) goto fail;
    c->requested=1;
    for(unsigned i=0;i<4096;i++) {
        uint64_t now=a->now(a->context);
        if(now>=end) break;
        int pending=soc1_event_pending(a);
        if(pending<0) break;
        if(!pending) {
            if(d->scanner.wait_us(a->context,end-now<1000?(unsigned)(end-now):1000)) break;
            continue;
        }
        uint8_t event[2304];
        int n=soc1_axi_event(a,event,sizeof event,end);
        if(n!=52 || read16(event)!=52 || (read16(event+2)&0xe00f)!=0xe000 ||
           read16(event+16)!=36 || read16(event+18)!=0xe000 || event[20]!=0x10) break;
        const uint8_t *b=event+28;
        if(b[0] || b[1]!=c->token) continue;
        unsigned interval=read16(b+12);
        if(b[2] || b[3]!=ch || b[4] || b[5]!=(ch>14?2:1) || b[6] ||
           b[9] || b[10] || read16(b+14) || !interval || interval>ms) break;
        uint64_t until=start+1000ull*interval;
        if(!soc1_axi_owned(a) || a->now(a->context)>=until) break;
        c->until=until;
        return 0;
    }
fail:
    soc1_release_channel(d,c,end);
    return -1;
}
