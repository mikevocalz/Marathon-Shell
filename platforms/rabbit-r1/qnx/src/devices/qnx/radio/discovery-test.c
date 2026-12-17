#include "discovery-fixture.h"
static int owned(void *p) {
    assert(p==wifi);
    if(fault==25 && wifi[0x7000/4]==2) wifi[0x7000/4]=1;
    if(fault==12 && wifi[0x6020/4]) return -1;
    if(fault==13 && wifi[0x6020/4]) wifi[0x6020/4]=1;
    if(fault==14 && wifi[0x6010/4]) PDMA[0x208/4]=2;
    return fault==1 || (fault==3 && cmd==2) ? -1 : 1;
}
static uint8_t staging[0x400000];
static int wait_us(void *p,unsigned us) { (void)p;(void)us;return -1; }

int main(void) {
    tail_byte=87;
    static const char *names[]={"soc1_0_ram_mcu_1_1_hdr.bin","soc1_0_ram_bt_1_1_hdr.bin",
        "soc1_0_ram_wifi_1_1_hdr.bin","soc1_0_patch_mcu_1_1_hdr.bin","WIFI_RAM_CODE_soc1_0_1_1.bin"};
    struct firmware_blob files[5];
    uint8_t *buf[5];
    for(unsigned i=0;i<5;i++) {
        FILE *f=fopen(names[i],"rb");assert(f && !fseek(f,0,SEEK_END));
        long n=ftell(f);assert(n>0);rewind(f);
        buf[i]=malloc(n);assert(buf[i] && fread(buf[i],1,n,f)==(size_t)n);
        fclose(f);files[i]=(struct firmware_blob){buf[i],(size_t)n};
    }
    for(fault=0;fault<=28;fault++) {
        uint8_t cal[2050]={1,8,[197]=1,[240]=fault==5?0:1,[2047]=87,[2049]=99};
        struct soc1_image image;
        assert(!soc1_stage_verified(&image,files,cal,sizeof cal,staging,sizeof staging));
        struct soc1_discovery d={0};
        memset(wifi,0,sizeof wifi);
        tx=rx=cmd=clock_ticks=0;
        wifi[0x601c/4]=0x4000a000u;
        wifi[0x605c/4]=wifi[0x60d4/4]=0x31174065;
        wifi[0x7000/4]=fault==23?UINT32_MAX:1;
        if(fault==24) PDMA[0x1f4/4]=8;
        if(fault==15) wifi[0x6100/4]=UINT32_MAX;
        dual=fault!=4 && fault!=5;
        struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=BASE,.pdma=PDMA,
            .register_bytes=4096,.context=wifi,.now=step,.owned=owned};
        struct soc1_policy policy={{'U','S'},{3,1,{36,1,6}},{8,0,0}};
        if(fault==6) policy.channels.channel[2]=1;
        if(fault==7) policy.flags[2]=1;
        if(fault==8) policy.country[1]=0;
        if(fault==10) a.prepared=1;
        if(fault==11) a.poisoned=1;
        if(fault==26) a.bytes--;
        if(fault==27) a.register_bytes=0x500;
        if(fault==28) a.lpctl=wifi;
        int result=soc1_start_discovery(&d,&a,wifi,sizeof wifi,&image,&policy,enable,wait_us,fault==16?10:1000);
        assert(wifi[0x605c/4]==0x31174065 && wifi[0x60d4/4]==0x31174065);
        if(fault>=26) {
            assert(result<0 && !d.attempted && wifi[0x7000/4]==1 && !wifi[0x6010/4] &&
                   !a.prepared && !PDMA[0x330/4] && !cmd && !tx);
        } else if(fault>=12) {
            assert(result<0 && a.poisoned && !d.scanner.radio && !cmd && !tx && !(PDMA[0x208/4]&5));
            if(fault==15) assert(wifi[0x601c/4]==0x4000a000u && !wifi[0x6010/4]);
        } else if(fault==1 || (fault>=6 && fault!=9)) {
            assert(result<0 && !tx && !cmd && !d.attempted && !d.scanner.radio);
        } else if(fault==2 || fault==3 || fault==9) {
            assert(result<0 && a.poisoned && !d.scanner.radio && !d.radio.ready);
        } else {
            assert(wifi[0x601c/4]==0x4018a001u);
            assert(wifi[0x7000/4]==2 && PDMA[0x208/4]==0x44001875);
            assert(PDMA[0x160/4]==16 && PDMA[0x260/4]==0x20002 && PDMA[0x264/4]==0x20002);
            assert(!result && d.scanner.radio && cmd==4 && !image.calibration.bytes[4]);
            assert(soc1_start_discovery(&d,&a,wifi,sizeof wifi,&image,&policy,enable,wait_us,1000)<0);
            struct scan_endpoint e={.state=SCAN_REQUEST};
            d.scanner.endpoint=&e;
            assert(r1_scan_step(&d.scanner)==1 && scan_state_of(&e)==SCAN_RESULTS);
            wifi[0x7000/4]=1;
            assert(r1_scan_step(&d.scanner)<0 && !e.heartbeat);
            assert(e.result.count==1 && e.result.ap[0].length==2 && !memcmp(e.result.ap[0].ssid,"QA",2));
        }
    }
    for(unsigned i=0;i<5;i++) free(buf[i]);
    puts("PASS SOC1 firmware staging, DMA model, N9, capability query, passive domain, calibration and Settings scan response");
    puts("PASS host ownership, polling DMA activation, firmware reclaim, stale rings, IRQ conflict and MCU error refusal");
    puts("PASS AXI scheduler quotas, preserved firmware group, corrupt readback, lost grant, busy controller, missing bank and deadline");
    puts("PASS stale DMA, changed chip identity, invalid owner, DMA refusal, revoked access, 5 GHz hardware and factory limits, duplicate and disabled channels");
}
