#include "qwdi-scan.h"
#include <stdlib.h>
#include <string.h>

/* Preserve PHY and RSN information from the actual management frame.
 * flags use the wpa_scan_res WPA_SCAN_* bit assignments. */
enum { NO_QUALITY=1, NO_NOISE=2, NO_LEVEL=4, DBM=8 };
typedef Qwdi_Bssid_Info_t Bss;
typedef QwdiGetScanResultsRsp_t Reply;
static unsigned frequency(unsigned ch) {
    if(ch==14) return 2484;
    return ch<=13?2407+ch*5:5000+ch*5;
}
static int select_channels(const struct soc1_channels *region,const QwdiScanReq_t *q,
                           struct soc1_channels *chosen) {
    uint8_t allowed[256]={0};
    if(soc1_validate_channels(region,allowed) || q->num_freqs>QWDI_MAX_SCAN_FREQ)
        return -1;
    /* QNX 2.11 includes probe-request extended capabilities even for
     * passive scans. Validate their framing but never transmit them. */
    if(q->extra_ies_len>sizeof q->extra_ies) return -1;
    for(size_t i=0;i<q->extra_ies_len;) {
        size_t left=q->extra_ies_len-i;
        if(left<2 || q->extra_ies[i+1]>left-2) return -1;
        i+=2u+q->extra_ies[i+1];
    }
    if(q->num_ssids || q->num_filter_ssids || q->bssid_length ||
       q->p2p_probe || q->mac_addr_rand || q->sched_scan_plans_num || q->duration_mandatory ||
       q->relative_rssi_set || q->oce_scan || q->p2p_include_6ghz || q->filter_rssi ||
       q->flag&~(QWDI_SCAN_FLAG_FLUSH|QWDI_SCAN_FLAG_LOW_PRIORITY)) return -1;
    for(unsigned i=0;i<region->count;i++) {
        uint8_t ch=region->channel[i];
        unsigned j=0;
        while(j<q->num_freqs && q->freqs[j]!=frequency(ch)) j++;
        if(q->num_freqs && j==q->num_freqs) continue;
        chosen->channel[chosen->count++]=ch;
        if(ch>14) chosen->band5=1;
    }
    /* Reject duplicate or out-of-policy frequencies instead of broadening
     * the request to a different set of channels. */
    return chosen->count && (!q->num_freqs || chosen->count==q->num_freqs)?0:-1;
}

static size_t record_size(const struct soc1_frame *f) {
    const size_t a=_Alignof(Bss);
    size_t n=offsetof(Bss,ie)+f->bytes-36;
    return (n+a-1)/a*a;
}
static void write_bss(uint8_t *dest,const struct soc1_frame *f,const struct soc1_ap *ap) {
    const uint8_t *m=f->mpdu;
    Bss entry={0};
    entry.length=(unsigned)record_size(f);
    memcpy(entry.mac_addr,ap->mac,6);
    entry.ssid.ssid_len=ap->length;
    memcpy(entry.ssid.ssid,ap->ssid,ap->length);
    entry.freq=(int)frequency(ap->channel);
    entry.flags=NO_QUALITY|NO_NOISE;
    if(ap->rcpi<=220) {
        entry.flags|=DBM;
        entry.rssi=(int)ap->rcpi/2-110;
    } else entry.flags|=NO_LEVEL;
    entry.beacon_int=m[32]+256u*m[33];
    entry.caps=m[34]+256u*m[35];
    for(unsigned i=0;i<8;i++) entry.tsf|=(uint64_t)m[24+i]<<(8*i);
    entry.ie_len=f->bytes-36;
    memcpy(dest,&entry,offsetof(Bss,ie));
    memcpy(dest+offsetof(Bss,ie),m+36,entry.ie_len);
}

int soc1_qwdi_passive(struct scan_worker *w,const QwdiScanReq_t *q,uint64_t end,
                      void *out,size_t capacity,QwdiGetScanResultsSizeRsp_t *info) {
    if(!info) return QWDI_RET_ERR_INVALID_PARAM;
    *info=(QwdiGetScanResultsSizeRsp_t){0};
    struct soc1_channels channels={0};
    if(!w || !q || !w->radio || !out || (uintptr_t)out%_Alignof(Reply) ||
       capacity<offsetof(Reply,bssid) || select_channels(&w->region,q,&channels) ||
       (channels.band5 && !w->caps.band5)) return QWDI_RET_ERR_INVALID_PARAM;
    struct soc1_frame *frames=calloc(32,sizeof *frames);
    if(!frames) return QWDI_RET_ERR_GENERAL;
    int rc=QWDI_RET_ERR_GENERAL;
    struct soc1_networks fresh={0};
    if(soc1_discover_frames(w->radio,++w->token,&channels,end,&fresh,w->wait_us,frames))
        goto done;
    size_t length=offsetof(Reply,bssid);
    for(unsigned i=0;i<fresh.count;i++) length+=record_size(frames+i);
    info->scan_result_size=(int)length;
    info->num_bssid=(int)fresh.count;
    if(length>capacity) {
        rc=QWDI_RET_ERR_INVALID_PARAM;
        goto done;
    }
    memset(out,0,length);
    Reply header={.list_size=(unsigned)(length-offsetof(Reply,bssid)),.num_bssid=fresh.count};
    memcpy(out,&header,offsetof(Reply,bssid));
    size_t pos=offsetof(Reply,bssid);
    for(unsigned i=0;i<fresh.count;i++) {
        write_bss((uint8_t *)out+pos,frames+i,&fresh.ap[i]);
        pos+=record_size(frames+i);
    }
    rc=QWDI_RET_SUCCESS;
done:
    free(frames);
    return rc;
}

/* The supplicant supplies its public RSN selection. Do not retain the
 * QWDI request or take over the four-way exchange. */
int soc1_qwdi_associate(struct soc1_join *j,const struct soc1_station *sta,
                         const struct soc1_frame *f,uint8_t ch,const QwdiAssociateReq_t *r,uint64_t end) {
    if(!j || j->phase!=JOIN_IDLE || !r || r->mode || r->reassoc || r->p2p ||
       r->wps || r->mgmt_frame_protection || r->req_handshake_offload ||
       r->req_key_mgmt_offload || r->wpa_proto!=QWDI_WPA_PROTO_RSN ||
       r->auth_alg!=QWDI_WPA_AUTH_ALG_OPEN || r->key_mgmt_suite!=QWDI_WPA_KEY_MGMT_PSK ||
       r->pairwise_suite!=QWDI_WPA_CIPHER_CCMP || r->group_suite!=QWDI_WPA_CIPHER_CCMP ||
       r->wpa_ie.wpa_ie_len>sizeof r->wpa_ie.wpa_ie_char ||
       (r->freq_params.freq && (unsigned)r->freq_params.freq!=frequency(ch)) ||
       (r->freq_params.channel && r->freq_params.channel!=ch)) return -1;
    struct soc1_join candidate={0};
    if(soc1_join_begin(&candidate,sta,f,ch,r->wpa_ie.wpa_ie_char,r->wpa_ie.wpa_ie_len,end) ||
       memcmp(candidate.ap.mac,r->bssid,6) || candidate.ap.length!=r->ssid.ssid_len ||
       memcmp(candidate.ap.ssid,r->ssid.ssid,candidate.ap.length)) return -1;
    *j=candidate;
    return 0;
}
