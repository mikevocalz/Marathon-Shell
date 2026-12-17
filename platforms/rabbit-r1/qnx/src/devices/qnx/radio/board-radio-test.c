#include "board-radio.h"
#include "discovery-fixture.h"
#include "../../../../physical/storage/factory-fixture.h"

static _Alignas(16) uint8_t shared[0x400000],tree[262144];
static unsigned rom,clock_ack,irq,polls;
static unsigned released,admitted,protected_calls,emi,peri,sent,read_count;
static uint8_t stream[26594];
static const struct firmware_blob *inputs;
enum { GOOD, BAD_GPT, BAD_FILE, WRONG_POOL, LOST_POOL, BAD_RESET, DENIED,
       BAD_READBACK, WRONG_DMA, LATE, STALE, UNKNOWN_CLOCK, ROM_REFUSED, MCU_TIMEOUT };
static int held(void *ctx) { assert(ctx==wifi); return !released; }
static int pinned(void *ctx,uint64_t addr,size_t n) {
    assert(ctx==wifi);
    assert((addr==0xbf000000 && n==sizeof shared) || (addr==BASE && n==sizeof pool));
    protected_calls++;
    if(fault==BAD_READBACK && protected_calls==5) shared[0]^=1;
    return fault==LOST_POOL && protected_calls==8 ? -1 : 1;
}
static int reg_read(void *ctx,uint32_t addr,uint32_t *v) {
    if(addr==0x18002600) {
        assert(ctx==wifi && released && !admitted);
        *v=++polls>2 && fault!=MCU_TIMEOUT?0x1d1e:0;
        return 0;
    }
    assert(held(ctx));
    switch(addr) {
    case 0x18002114:*v=rom;break;
    case 0x180c1204:*v=clock_ack;break;
    case 0x18002150:*v=irq;break;
    case 0x18007000:*v=0x30000;break;
    case 0x180b1010:*v=0x10020300;break;
    case 0x18002000:case 0x18002004:*v=0x8a00;break;
    case 0x10001380:*v=emi;break;
    case 0x10001388:*v=peri;break;
    default:assert(0);
    }
    return 0;
}
static int reg_write(void *ctx,uint32_t addr,uint32_t v) {
    assert(held(ctx));
    if(addr==0x18002114) rom=v;
    else if(addr==0x180c1204) {if(fault==ROM_REFUSED) return -1;clock_ack=v;}
    else if(addr==0x18002150) irq=v;
    else if(addr==0x18007000) assert(v==0x30000);
    else if(addr==0x10001380) emi=v;
    else {assert(addr==0x10001388);peri=v;}
    return 0;
}
static int board_wait(void *ctx,unsigned us) {assert(ctx==wifi && (us==1000 || us==20000));return 0;}
static int release_controller(void *ctx,uint64_t end) {
    assert(held(ctx) && clock_ticks<end && emi==0xbf && peri==0x100000);
    const unsigned starts[]={0,0x80000,0x140000};
    for(unsigned i=0;i<3;i++) {
        size_t len=inputs[i].size-48;
        assert(!memcmp(shared+starts[i],inputs[i].bytes+48,len));
        assert(shared[starts[i]+len]==0x5a);
    }
    assert(shared[0x177000]==0x5a && shared[0x1fe000]==0x5a);
    assert(rom==0x41410017 && clock_ack==0x42 && irq==0x208003);
    released=1;
    return 0;
}
static unsigned fifo(void *ctx) {
    assert(ctx==wifi && released && !admitted && polls==3);
    return 64|((sent==27 && read_count<11) || (sent==sizeof stream && read_count<22));
}
static void write_byte(void *ctx,uint8_t byte) {
    assert(ctx==wifi && sent<sizeof stream);
    stream[sent++]=byte;
}
static uint8_t read_byte(void *ctx) {
    static const uint8_t ack[22]={128,64,5,0,2,1,1,0,0,0,0,128,64,5,0,2,7,1,0,0,0,0};
    assert(ctx==wifi && read_count<22);
    unsigned i=read_count++;
    return ack[i]^(fault==BAD_RESET && i==19);
}
static int grant(void *ctx,uint64_t end) {
    assert(ctx==wifi && released && !admitted && clock_ticks<end);
    assert(sent==sizeof stream && read_count==22);
    assert(!memcmp(stream+39,inputs[3].bytes+30,inputs[3].size-30));
    assert(!memcmp(stream+26583,(uint8_t[]){128,64,5,0,1,7,1,0,4,0,0},11));
    if(fault==DENIED) return -1;
    admitted=1;
    return 0;
}
static int is_owner(void *ctx) {assert(ctx==wifi);return admitted;}
static int start(void *ctx,uint64_t end) {
    assert(admitted);
    const uint8_t *n9=inputs[4].bytes+0xf50+0x150+0x2590;
    assert(!memcmp(shared+0x177000,n9,0x75470));
    assert(!memcmp(shared+0x1fe000,n9+0x75470,0x236d0));
    assert(shared[0x177000+0x75470]==0x5a && shared[0x1fe000+0x236d0]==0x5a);
    return enable(ctx,end);
}
int main(int argc,char **argv) {
    assert(argc==3);
    FILE *fp=fopen(argv[1],"rb");assert(fp);
    size_t len=fread(tree,1,sizeof tree,fp);fclose(fp);
    image=fopen(argv[2],"rb");assert(image);
    const char *names[]={"soc1_0_ram_mcu_1_1_hdr.bin","soc1_0_ram_bt_1_1_hdr.bin",
        "soc1_0_ram_wifi_1_1_hdr.bin","soc1_0_patch_mcu_1_1_hdr.bin","WIFI_RAM_CODE_soc1_0_1_1.bin"};
    struct firmware_blob files[5];
    uint8_t *buf[5];
    for(unsigned i=0;i<5;i++) {
        fp=fopen(names[i],"rb");assert(fp && !fseek(fp,0,SEEK_END));
        long n=ftell(fp);assert(n>0);rewind(fp);
        buf[i]=malloc(n);assert(buf[i] && fread(buf[i],1,n,fp)==(size_t)n);
        fclose(fp);files[i]=(struct firmware_blob){buf[i],(size_t)n};
    }
    uint8_t config[121];
    fp=fopen("WMT_SOC.cfg","rb");assert(fp);
    assert(fread(config,1,sizeof config,fp)==sizeof config && fgetc(fp)==EOF);
    fclose(fp);
    inputs=files;
    struct fixture f;
    struct r1_bus storage={&f,get,request,tick};
    struct soc1_policy policy={{'U','S'},{3,1,{36,1,6}},{8,0,0}};
    dual=1;
    for(fault=0;fault<=MCU_TIMEOUT;fault++) {
        rom=0x41410011;clock_ack=0x43;irq=2;polls=0;
        tx=rx=cmd=clock_ticks=0;
        released=admitted=sent=read_count=protected_calls=emi=peri=0;
        memset(wifi,0,sizeof wifi);
        memset(shared,0x5a,sizeof shared);
        struct soc1_board b={
            .wmt_config={config,sizeof config},
            .domain={wifi,held,pinned,reg_read,reg_write,board_wait,0,0,{0}},
            .dma={.pool=pool,.bytes=sizeof pool,.physical=BASE,.pdma=PDMA,
                  .register_bytes=4096,.context=wifi,.now=step,.owned=is_owner},
            .btif={wifi,fifo,write_byte,read_byte,step},.wifi=wifi,.aperture=sizeof wifi,
            .shared=shared,.shared_size=sizeof shared,.shared_phys=0xbf000000,
            .release_to_btif=release_controller,.admit_wlan=grant,.authorize_dma=start};
        prepare(&f,0);
        if(fault==BAD_GPT) f.bad_copy=1;
        if(fault==BAD_FILE) buf[2][900]^=1;
        if(fault==WRONG_POOL) b.shared_phys-=0x1000000;
        if(fault==WRONG_DMA) b.dma.physical-=0x1000000;
        if(fault==UNKNOWN_CLOCK) b.wmt_config.size--;
        if(fault==STALE) b.dma.prepared=1;
        int rc;
        if(fault==GOOD) {
            b.wmt_config=(struct firmware_blob){0};
            rc=soc1_board_load(&b,tree,len,&storage,&policy,50000);
            assert(!b.wmt_config.bytes && !b.wmt_config.size);
        } else rc=soc1_board_start(&b,tree,len,&storage,files,&policy,fault==LATE?1:50000);
        if(fault==BAD_FILE) buf[2][900]^=1;
        if(fault==GOOD) {
            assert(!rc && b.session.scanner.radio && cmd==4);
            struct scan_endpoint e={.state=SCAN_REQUEST};
            b.session.scanner.endpoint=&e;
            assert(r1_scan_step(&b.session.scanner)==1 && scan_state_of(&e)==SCAN_RESULTS);
            assert(e.result.count==1 && e.result.ap[0].length==2);
        } else {
            assert(rc<0 && !b.session.scanner.radio && !cmd && !tx);
            if(fault==LOST_POOL || fault==BAD_READBACK || fault==BAD_RESET || fault==DENIED ||
               fault==ROM_REFUSED || fault==MCU_TIMEOUT) {
                assert(b.attempted && b.domain.retired && b.dma.poisoned && !admitted);
                if(fault==LOST_POOL || fault==BAD_READBACK || fault==ROM_REFUSED) assert(!released);
                if(fault==MCU_TIMEOUT) assert(released && polls==11 && !sent);
            } else assert(!b.attempted && !released && !protected_calls && shared[0]==0x5a);
        }
        if(b.attempted) {
            unsigned before=f.cmds;
            assert(soc1_board_start(&b,tree,len,&storage,files,&policy,50000)<0 && f.cmds==before);
        }
    }
    for(unsigned i=0;i<5;i++) free(buf[i]);
    fclose(image);
    puts("PASS modeled R1 storage, WMT ROM, BTIF patch/reset, N9, Settings scan and 13 startup failures");
}
