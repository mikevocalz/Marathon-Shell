#include "btif.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct bus {
    uint8_t out[26600], ack[11];
    unsigned sent, taken, mode;
    uint64_t ticks;
};
static uint64_t clock_tick(void *ctx) { return ++((struct bus *)ctx)->ticks; }
static uint32_t status(void *ctx) {
    struct bus *b=ctx;
    if (b->mode==1) return 0;
    if (b->mode==2) return UINT32_MAX;
    if (b->sent==27 && b->taken<11) return b->mode==3?64:65;
    if (b->mode==4 && b->sent==26583) return 32;
    return b->sent%3 ? 32 : 64;
}
static void put(void *ctx, uint8_t v) {
    struct bus *b=ctx;
    assert(b->sent < sizeof b->out);
    b->out[b->sent++]=v;
}
static uint8_t get(void *ctx) {
    struct bus *b=ctx;
    assert(b->taken<11);
    return b->ack[b->taken++];
}
int main(void) {
    uint8_t file[26574];
    FILE *fp=fopen("firmware/soc1_0_patch_mcu_1_1_hdr.bin","rb");
    assert(fp && fread(file,1,sizeof file,fp)==sizeof file && fgetc(fp)==EOF);
    fclose(fp);
    struct firmware_blob blob={file,sizeof file};
    for(unsigned i=0;i<16;i++) {
        struct bus b={.ack={128,64,5,0,2,1,1,0,0,0,0}};
        if(i<5) b.mode=i;
        else b.ack[i-5]^=1;
        struct btif_port port={&b,status,put,get,clock_tick};
        int result=btif_patch_pio(&port,&blob,20000);
        if (!i) {
            assert(!result && b.sent==26583 && b.taken==11);
            assert(!memcmp(b.out,(uint8_t[]){128,64,21,0,1,1,17,0},8));
            assert(!memcmp(b.out+25,(uint8_t[]){0,0,188,103,0,0,0,0,0,0,0,0,0,0},14));
            assert(!memcmp(b.out+39,file+30,sizeof file-30));
        } else {
            assert(result<0);
            if(i!=4) assert(b.sent<=27);
            else assert(result==-7);
        }
    }
    puts("PASS BTIF byte stream, TX thresholds, invalid status, timeouts, corrupted ACKs, raw patch and final drain");
}
