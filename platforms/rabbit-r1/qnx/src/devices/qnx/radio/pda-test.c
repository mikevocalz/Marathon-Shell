#include "pda.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
static uint8_t file[26574];
static unsigned calls,rx,fail,corrupt,pos;
static uint64_t now(void *ctx){ (void)ctx;return calls; }
static int write_packet(void *ctx,const uint8_t *p,size_t n,int raw,uint64_t end){
    assert(now(ctx)<end);
    if(!calls) {
        assert(!raw && n==21 && !memcmp(p+5,(uint8_t[]){0,192,1,0,176,103,0,0},8));
    } else if(calls==1) {
        assert(raw && rx==1 && n==12 && p[0]==188 && p[1]==103);
    } else {
        assert(raw && n<=1000 && pos+n<=sizeof file && !memcmp(file+pos,p,n));
        pos+=n;
    }
    return ++calls==fail?(int)n-1:(int)n;
}
static int receive(void *ctx,uint8_t *p,size_t n,uint64_t end) {
    assert(calls==1 && n==5 && now(ctx)<end);
    ++rx;
    memcpy(p,(uint8_t[]){2,1,1,0,corrupt},5);
    return 5;
}
int main(void) {
    FILE *f=fopen("soc1_0_patch_mcu_1_1_hdr.bin","rb");
    assert(f && fread(file,1,sizeof file,f)==sizeof file); fclose(f);
    struct firmware_blob data={file,sizeof file};
    const struct wmt_link link={NULL,write_packet,receive,now};
    for(fail=0;fail<=29;++fail){
        calls=rx=0; pos=30;
        int result=send_soc1_patch(&link,&data,40);
        if(fail)assert(result<0 && calls==fail);
        else assert(!result && calls==29 && pos==sizeof file);
    }
    calls=rx=0;corrupt=1;
    assert(send_soc1_patch(&link,&data,40)==-3 && calls==1);
    calls=rx=corrupt=0;pos=30;
    assert(send_soc1_patch(&link,&data,7)==-5 && calls==7);
    puts("PASS MT6765 PDA config, ACK, 27 fragments, 29 short sends, rejected ACK and deadline");
}
