#include "qwdi-control.h"
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/resmgr.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* QNX SDP 8.0 QWDI 2.11. The devctl nbytes field is the larger of the
 * request and reply sizes. The received length is authoritative for input. */
struct soc1_control {
    iofunc_attr_t attr;
    resmgr_connect_funcs_t connect;
    resmgr_io_funcs_t io;
    dispatch_t *dispatch;
    dispatch_context_t *ctx;
    int attachment,initialized,complete;
    struct soc1_discovery *radio;
    struct soc1_tap tap;
    iofunc_notify_t notify[3];
    QwdiEvent_t event;
    iofunc_ocb_t *owner;
    size_t pending;
    QwdiGetScanResultsSizeRsp_t info;
    _Alignas(QwdiGetScanResultsRsp_t) uint8_t scan[QWDI_MAX_RESPONSE_SIZE];
};
static int features(const struct scan_worker *w,QwdiGetHwFeatureDataRsp_t *out) {
    static const int rates[]={10,20,55,110,60,90,120,180,240,360,480,540};
    uint8_t seen[256]={0};
    if(soc1_validate_channels(&w->region,seen)) return QWDI_RET_ERR_GENERAL;
    for(unsigned band=0;band<2;band++) {
        QwdiHwFeature_t *mode=&out->hw_modes[out->num_modes];
        for(unsigned i=0;i<w->region.count;i++) {
            unsigned ch=w->region.channel[i];
            if((ch>14)!=band) continue;
            if(mode->num_channels>=QWDI_MAX_CHANNEL_NUM) return QWDI_RET_ERR_GENERAL;
            QwdiChannelInfo_t *c=&mode->channels[mode->num_channels++];
            c->chan=ch;
            c->freq=band?5000+5*ch:ch==14?2484:2407+5*ch;
            c->flag=2; /* HOSTAPD_CHAN_NO_IR */
        }
        if(!mode->num_channels) continue;
        mode->mode=band?QWDI_HW_MODE_IEEE80211A:QWDI_HW_MODE_IEEE80211G;
        for(unsigned i=band?4:0;i<sizeof rates/sizeof *rates;i++)
            mode->rates[mode->num_rates++]=rates[i];
        out->num_modes++;
    }
    return QWDI_RET_SUCCESS;
}
static int handle(struct soc1_control *s,const QwdiMsgHeader_t *h,const void *in,
                  void *out,size_t capacity,size_t *length) {
    struct scan_worker *w=&s->radio->scanner;
    struct soc1_axi *a=s->radio->radio.bus;
    if(!a || !soc1_axi_owned(a) || a->poisoned || !s->radio->radio.ready)
        return QWDI_RET_ERR_GENERAL;
    if(!s->initialized && h->command_id!=QWDI_CMD_INIT) return QWDI_RET_ERR_GENERAL;
#define RESPONSE(T) if(capacity<sizeof(T)) return QWDI_RET_ERR_INVALID_PARAM; \
    *length=sizeof(T); memset(out,0,sizeof(T))
    switch(h->command_id) {
    case QWDI_CMD_INIT: {
        const QwdiInitReq_t *r=in;
        if(h->msg_size!=sizeof *r || s->initialized || memcmp(r->ifname,"wlan0",6))
            return QWDI_RET_ERR_INVALID_PARAM;
        RESPONSE(QwdiInitRsp_t);
        QwdiInitRsp_t *reply=out;
        reply->iftype=QWDI_WPA_IF_STATION;reply->ifmode=QWDI_IF_MODE_STA;
        reply->version=QWDI_VERSION;reply->version_mismatch=r->version!=QWDI_VERSION;
        reply->scan_timeout=8;memcpy(reply->ifname,"wlan0",6);
        s->initialized=!reply->version_mismatch;
        return 0;
    }
    case QWDI_CMD_DEINIT:
        s->initialized=s->complete=0;s->pending=0;s->owner=NULL;
        memset(s->scan,0,sizeof s->scan);
        return 0;
    case QWDI_CMD_GET_MAC_ADDR:
        RESPONSE(QwdiGetMacAddrRsp_t);
        memcpy(((QwdiGetMacAddrRsp_t *)out)->addr,w->caps.mac,6);
        return 0;
    case QWDI_CMD_GET_CAPA: {
        RESPONSE(QwdiGetCapaRsp_t);
        QwdiGetCapaRsp_t *r=out;
        r->has_capability=1;
        r->capa.auth=QWDI_WPA_DRIVER_AUTH_OPEN;
        /* Keep key offload disabled until the firmware key path exists. */
        return 0;
    }
    case QWDI_CMD_GET_HW_FEATURE_DATA:
        RESPONSE(QwdiGetHwFeatureDataRsp_t);
        return features(w,out);
    case QWDI_CMD_SCAN2: {
        if(s->pending || h->msg_size!=sizeof(QwdiScanReq_t) || s->radio->channel) return QWDI_RET_ERR_INVALID_PARAM;
        s->complete=0;
        uint64_t now=a->now(a->context);
        if(now>UINT64_MAX-7000000) return QWDI_RET_ERR_GENERAL;
        int rc=soc1_qwdi_passive(w,in,now+7000000,s->scan,sizeof s->scan,&s->info);
        if(!rc) {
            _Static_assert(sizeof(QwdiScanInfo_t)<=QWDI_MAX_EVENT_DATA_SIZE,"scan event");
            s->complete=1;
            s->event=(QwdiEvent_t){.hdr={QWDI_EVENT_SCAN_RESULTS,sizeof(QwdiScanInfo_t)}};
            s->pending=sizeof(QwdiEventHeader_t)+sizeof(QwdiScanInfo_t);
            if(IOFUNC_NOTIFY_INPUT_CHECK(s->notify,1,1))
                iofunc_notify_trigger(s->notify,1,IOFUNC_NOTIFY_INPUT);
        }
        return rc;
    }
    case QWDI_CMD_GET_SCAN_COMPLETE:
        RESPONSE(QwdiGetScanCompleteRsp_t);
        ((QwdiGetScanCompleteRsp_t *)out)->completed=s->complete;
        return 0;
    case QWDI_CMD_GET_SCAN_RESULTS_SIZE:
        if(!s->complete) return QWDI_RET_ERR_GENERAL;
        RESPONSE(QwdiGetScanResultsSizeRsp_t);
        memcpy(out,&s->info,sizeof s->info);
        return 0;
    case QWDI_CMD_GET_SCAN_RESULTS:
        if(!s->complete || (size_t)s->info.scan_result_size>capacity) return QWDI_RET_ERR_INVALID_PARAM;
        *length=(size_t)s->info.scan_result_size;
        memcpy(out,s->scan,*length);
        return 0;
    case QWDI_CMD_SET_COUNTERMEASURES: {
        const QwdiSetCounterMeasuresReq_t *r=in;
        /* No TKIP support. Only acknowledge the cold-start reset. */
        if(h->msg_size!=sizeof *r) return QWDI_RET_ERR_INVALID_PARAM;
        return !r->enabled && !s->radio->channel?0:QWDI_RET_ERR_UNHANDLED_CMD;
    }
    case QWDI_CMD_SET_OPERSTATE: {
        const QwdiSetOperStateReq_t *r=in;
        if(h->msg_size!=sizeof *r) return QWDI_RET_ERR_INVALID_PARAM;
        /* A dormant TAP cannot pass traffic until station authorization. */
        return !r->operstate && !s->radio->channel?0:QWDI_RET_ERR_UNHANDLED_CMD;
    }
    case QWDI_CMD_SET_KEY: {
        const QwdiSetKeyReq_t *r=in;
        /* Startup cleanup on a cold, unassociated controller only. */
        if(h->msg_size==sizeof *r && !s->radio->channel && r->alg==QWDI_WPA_ALG_NONE &&
           !r->key_len && r->key_idx>=0 && r->key_idx<6) return 0;
        return QWDI_RET_ERR_UNHANDLED_CMD;
    }
    default:return QWDI_RET_ERR_UNHANDLED_CMD;
    }
#undef RESPONSE
}
/* The supplicant polls and reads the control descriptor. Reporting EOF
 * while idle would keep its event loop permanently runnable. */
static int watch(resmgr_context_t *c,io_notify_t *m,RESMGR_OCB_T *o) {
    struct soc1_control *s=(struct soc1_control *)o->attr;
    if(o!=s->owner) return EACCES;
    return iofunc_notify(c,m,s->notify,s->pending?_NOTIFY_COND_INPUT:0,NULL,NULL);
}
static int receive_event(resmgr_context_t *c,io_read_t *m,RESMGR_OCB_T *o) {
    struct soc1_control *s=(struct soc1_control *)o->attr;
    int rc=iofunc_read_verify(c,m,o,NULL);
    if(rc) return rc;
    if(o!=s->owner) return EACCES;
    if(!s->pending) return EAGAIN;
    if(_IO_READ_GET_NBYTES(m)<s->pending) return EMSGSIZE;
    size_t bytes=s->pending;
    s->pending=0;
    _IO_SET_READ_NBYTES(c,bytes);
    return _RESMGR_PTR(c,&s->event,bytes);
}
static int disconnect_client(resmgr_context_t *c,io_close_t *m,RESMGR_OCB_T *o) {
    struct soc1_control *s=(struct soc1_control *)o->attr;
    iofunc_notify_remove(c,s->notify);
    return iofunc_close_dup_default(c,m,o);
}
static int release_client(resmgr_context_t *c,void *reserved,RESMGR_OCB_T *o) {
    struct soc1_control *s=(struct soc1_control *)o->attr;
    if(s->owner==o) {
        s->owner=NULL;s->initialized=s->complete=0;s->pending=0;
        memset(s->scan,0,sizeof s->scan);
    }
    return iofunc_close_ocb_default(c,reserved,o);
}
static void clear_key_payload(io_devctl_t *m,size_t prefix,size_t bytes) {
    volatile uint8_t *q=(volatile uint8_t *)m+prefix;
    for(size_t i=0;i<bytes;i++) q[i]=0;
}
static int command(resmgr_context_t *c,io_devctl_t *m,RESMGR_OCB_T *o) {
    int rc=iofunc_devctl_default(c,m,o);
    if(rc!=_RESMGR_DEFAULT) return rc;
    if(m->i.dcmd!=DCMD_QWDI_CMD) return ENOTTY;
    QwdiMsgHeader_t h;
    size_t prefix=sizeof m->i+sizeof h;
    if(c->info.srcmsglen<(long)prefix || c->info.msglen<(long)prefix) return EINVAL;
    memcpy(&h,(char *)m+sizeof m->i,sizeof h);
    /* Wipe even rejected key requests. Bound the scrub by bytes actually
     * received, never by a caller-supplied length or reply capacity. */
    size_t received=(size_t)(c->info.srcmsglen<c->info.msglen?
        c->info.srcmsglen:c->info.msglen)-prefix;
    struct soc1_control *s=(struct soc1_control *)o->attr;
    int error=0;
    if(c->info.srcmsglen>c->info.msglen || h.msg_size!=received ||
       c->info.dstmsglen<(long)(sizeof m->o+sizeof h) ||
       (size_t)c->info.dstmsglen>sizeof m->o+sizeof h+sizeof(QwdiGetHwFeatureDataRsp_t))
        error=EINVAL;
    else if(s->owner && s->owner!=o) error=EBUSY;
    if(error) {
        if(h.command_id==QWDI_CMD_SET_KEY) clear_key_payload(m,prefix,received);
        return error;
    }
    size_t cap=(size_t)c->info.dstmsglen-sizeof m->o-sizeof h;
    size_t n=0;
    void *out=(char *)m+sizeof m->o+sizeof h;
    const void *in=(char *)m+prefix;
    /* Init has both a request and a response. Preserve the request when
     * constructing the reply in the same resource-manager message. */
    QwdiInitReq_t init;
    if(h.command_id==QWDI_CMD_INIT && h.msg_size==sizeof init) {
        memcpy(&init,in,sizeof init);in=&init;
    }
    rc=handle(s,&h,in,out,cap,&n);
    if(!rc && s->initialized) s->owner=o;
    if(h.command_id==QWDI_CMD_SET_KEY) clear_key_payload(m,prefix,received);
    if(rc) n=0;
    h.msg_size=n;
    memset(&m->o,0,sizeof m->o);m->o.ret_val=rc;m->o.nbytes=n+sizeof h;
    memcpy((char *)m+sizeof m->o,&h,sizeof h);
    return _RESMGR_PTR(c,&m->o,sizeof m->o+sizeof h+n);
}
void soc1_control_close(struct soc1_control *s) {
    if(!s) return;
    if(s->attachment>=0) resmgr_detach(s->dispatch,s->attachment,_RESMGR_DETACH_ALL);
    if(s->ctx) dispatch_context_free(s->ctx);
    if(s->dispatch) dispatch_destroy(s->dispatch);
    if(s->tap.name[0]) soc1_tap_close(&s->tap);
    free(s);
}
struct soc1_control *soc1_control_open(struct soc1_discovery *d) {
    if(!d || !d->radio.ready || d->scanner.radio!=&d->radio || !d->radio.bus ||
       d->radio.bus->poisoned || !soc1_axi_owned(d->radio.bus)) return NULL;
    struct soc1_control *s=calloc(1,sizeof *s);
    if(!s) return NULL;
    s->radio=d;s->attachment=-1;
    if(soc1_tap_prepare(&s->tap,d->scanner.caps.mac)) goto fail;
    s->dispatch=dispatch_create();
    if(!s->dispatch) goto fail;
    resmgr_attr_t attr={.nparts_max=4,.msg_max_size=65536};
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS,&s->connect,_RESMGR_IO_NFUNCS,&s->io);
    IOFUNC_NOTIFY_INIT(s->notify);
    s->io.devctl=command;
    s->io.notify=watch;s->io.read=receive_event;
    s->io.close_dup=disconnect_client;s->io.close_ocb=release_client;
    iofunc_attr_init(&s->attr,S_IFCHR|0600,NULL,NULL);
    s->attachment=resmgr_attach(s->dispatch,&attr,"/dev/wlan0_ctrl",_FTYPE_ANY,0,
                                &s->connect,&s->io,&s->attr);
    if(s->attachment<0) goto fail;
    s->ctx=dispatch_context_alloc(s->dispatch);
    if(!s->ctx) goto fail;
    return s;
fail:
    soc1_control_close(s);
    return NULL;
}
int soc1_control_poll(struct soc1_control *s) {
    if(!s || !s->ctx) return -1;
    struct timespec timeout={.tv_nsec=10000000};
    if(dispatch_timeout(s->dispatch,&timeout)<0) return -1;
    dispatch_context_t *c=dispatch_block(s->ctx);
    if(!c) return errno==ETIMEDOUT || errno==EINTR?0:-1;
    s->ctx=c;
    if(dispatch_handler(c)>=0) return 1;
    return errno==ETIMEDOUT || errno==EINTR?0:-1;
}

int soc1_control_eapol(struct soc1_control *s,const struct soc1_join *j) {
    if(!s || !s->initialized || !s->owner || !j ||
       memcmp(j->station.local,s->tap.local,6)) return -1;
    const struct soc1_channel *ch=s->radio->channel;
    if(!s->radio->radio.ready || !s->radio->radio.channel_active || !ch ||
       !ch->active || ch->number!=j->ap.channel || ch->own_mac!=j->station.own_mac)
        return -1;
    return soc1_join_eapol(s->radio->radio.bus,j,s->tap.fd,ch->until);
}
