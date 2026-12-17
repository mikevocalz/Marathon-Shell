#include "scan-fixture.h"
#include "qwdi-scan.h"

static const uint8_t ies[]={0,3,'R',0,'1',3,1,6,
    48,20,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,2,0,0};
static int receive(void *ctx,unsigned us) {
    unsigned k=(regs[0x408/4]+1)%256;
    int rc=wait_for_dma(ctx,us);
    if(remaining==0 && !dual) {
        uint32_t *d=(uint32_t *)(pool+0x140000+k*16);
        uint8_t *p=pool+(d[0]-0xbe000000u);
        uint8_t *frame=p+40;
        memmove(frame,p+16,36);
        memset(p+16,0,24);
        p[28]=102;
        p[3]=0xe8;
        frame[24]=23;frame[31]=4;frame[32]=100;frame[34]=17;
        memcpy(frame+36,ies,sizeof ies);
        p[0]=40+36+sizeof ies;
        d[1]=0xc0000000u|((uint32_t)p[0]<<16);
    }
    return rc;
}

static void association(void) {
    static QwdiAssociateReq_t req;
    struct soc1_station station={.local={2,3,4,5,6,7},.wlan=9};
    struct soc1_join join={0};
    struct soc1_frame f={.bytes=36+sizeof ies+4,.mpdu={[0]=128,[10]=2,[16]=2,[34]=17}};
    memcpy(f.mpdu+36,ies,sizeof ies);
    memcpy(f.mpdu+36+sizeof ies,(uint8_t[]){1,2,130,132},4);
    req.bssid[0]=2;
    req.ssid.ssid_len=3;memcpy(req.ssid.ssid,ies+2,3);
    req.wpa_proto=QWDI_WPA_PROTO_RSN;
    req.key_mgmt_suite=QWDI_WPA_KEY_MGMT_PSK;
    req.auth_alg=QWDI_WPA_AUTH_ALG_OPEN;
    req.pairwise_suite=req.group_suite=QWDI_WPA_CIPHER_CCMP;
    req.wpa_ie.wpa_ie_len=22;memcpy(req.wpa_ie.wpa_ie_char,ies+8,22);
    req.freq_params.freq=2412;
    assert(soc1_qwdi_associate(&join,&station,&f,6,&req,100)<0);
    req.freq_params.freq=2437;
    req.ssid.ssid[2]='2';
    assert(soc1_qwdi_associate(&join,&station,&f,6,&req,100)<0);
    req.ssid.ssid[2]='1';
    assert(!soc1_qwdi_associate(&join,&station,&f,6,&req,100));
    assert(join.phase==JOIN_AUTH && join.station.port==SOC1_CLOSED);
    puts("PASS QWDI 2.11 association request, WPA2 selection, binary SSID and channel match");
}
int main(void) {
    association();
    struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
        .pdma=regs,.register_bytes=4096,.context=regs,.now=step,.owned=owns};
    struct soc1_hif h;
    struct soc1_startup s={.bus=&a,.hif=&h,.attempted=1,.ready=1};
    assert(!soc1_axi_prepare(&a,&h) && !soc1_axi_bind(&a));
    regs[0x208/4]=5;
    struct scan_worker w={.radio=&s,.wait_us=receive,.caps={.band5=1},
        .region={4,1,{1,6,11,36}}};
    QwdiScanReq_t request={.num_freqs=3,.freqs={2412,2437,2462}};
    QwdiGetScanResultsSizeRsp_t size={0};
    _Alignas(QwdiGetScanResultsRsp_t) uint8_t result[QWDI_MAX_RESPONSE_SIZE];
    memset(result,0xa5,sizeof result);
    stream=1;
    request.num_ssids=1;
    assert(soc1_qwdi_passive(&w,&request,50000,result,sizeof result,&size)!=0 && !tx);
    request.num_ssids=0;
    request.extra_ies[0]=127;request.extra_ies[1]=11;
    request.extra_ies_len=12;
    assert(soc1_qwdi_passive(&w,&request,50000,result,sizeof result,&size)!=0 && !tx);
    request.extra_ies_len=13;
    request.freqs[1]=2412;
    assert(soc1_qwdi_passive(&w,&request,50000,result,sizeof result,&size)!=0 && !tx);
    request.freqs[1]=5805;
    assert(soc1_qwdi_passive(&w,&request,50000,result,sizeof result,&size)!=0 && !tx);
    request.freqs[1]=2437;
    assert(soc1_qwdi_passive(&w,&request,50000,result,12,&size)!=0);
    assert(size.num_bssid==3 && size.scan_result_size>12 && result[0]==0xa5);
    assert(!soc1_qwdi_passive(&w,&request,50000,result,sizeof result,&size));
    QwdiGetScanResultsRsp_t header={0};
    size_t offset=offsetof(QwdiGetScanResultsRsp_t,bssid);
    memcpy(&header,result,offset);
    assert(header.num_bssid==3 && header.list_size+offset==(unsigned)size.scan_result_size);
    int found=0;
    for(unsigned i=0;i<header.num_bssid;i++) {
        Qwdi_Bssid_Info_t b={0};
        size_t base=offsetof(Qwdi_Bssid_Info_t,ie);
        assert(offset+base<sizeof result);
        memcpy(&b,result+offset,base);
        assert(b.freq==2437 && b.length>=base+b.ie_len && offset+b.length<=sizeof result);
        if(b.ie_len==sizeof ies) {
            assert(!memcmp(result+offset+base,ies,sizeof ies) && b.caps==17 && b.beacon_int==100);
            assert(b.tsf==0x0400000000000017ull && b.rssi==-59 && b.flags==11);
            assert(b.ssid.ssid_len==3 && !memcmp(b.ssid.ssid,"R\0" "1",3));
            ++found;
        } else assert(b.flags==7 && b.ie_len==3);
        offset+=b.length;
    }
    assert(found==1 && offset==(size_t)size.scan_result_size && result[offset]==0xa5);
    dual=1;
    w.region=(struct soc1_channels){33,1,{1,2,3,4,5,6,7,8,9,10,11,12,13,14,
        36,40,48,52,56,60,64,100,104,108,112,116,120,124,128,132,136,140,165}};
    request=(QwdiScanReq_t){0};
    assert(!soc1_qwdi_passive(&w,&request,50000,result,sizeof result,&size));
    assert(size.num_bssid==2);
    Qwdi_Bssid_Info_t first={0},second={0};
    memcpy(&first,result+offsetof(QwdiGetScanResultsRsp_t,bssid),offsetof(Qwdi_Bssid_Info_t,ie));
    memcpy(&second,result+offsetof(QwdiGetScanResultsRsp_t,bssid)+first.length,offsetof(Qwdi_Bssid_Info_t,ie));
    assert(first.freq==5180 && second.freq==5825);
    puts("PASS native QWDI passive scan, 2.4 and 5 GHz, binary SSID, complete RSN, dBm, TSF and bounded replies");
}
