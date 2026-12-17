#include "download.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t data[639704],ram[0x400000];
struct trace {unsigned frames,acks,bytes,fail,bad; uint8_t seq;};
static uint64_t now(void *p) {return ((struct trace *)p)->frames;}
static int submit(void *p,int q,const uint8_t *b,size_t n,uint64_t end) {
    struct trace *t=p;
    assert(t->frames<end && n>=64 && n<=2112 && b[0]+256u*b[1]==n && b[2]==0);
    assert(b[3]==(q?248:128) && b[5]==160 && b[7]==(q?3:2));
    assert(b[32]+256u*b[33]==n-32 && b[36]==!q && b[37]==160 && b[39]==++t->seq);
    if (q) {
        assert(t->bytes+n-64<=0x3630 && !memcmp(b+64,data+t->bytes,n-64));
        t->bytes+=(unsigned)n-64;
    } else {
        assert(n==76 && b[72]==15 && b[75]==128);
        assert(t->bytes==((unsigned[]){0,0xf50,0x10a0})[t->acks]);
    }
    return ++t->frames==t->fail;
}
static int result(void *p,uint8_t *b,size_t n,uint64_t end) {
    struct trace *t=p;
    assert(n==12 && t->frames<end);
    memcpy(b,(uint8_t[]){12,0,0,224,1,t->seq,0,0,0,1,0,0},12);
    ++t->acks;
    if (t->bad) b[t->bad-1]^=1;
    return 12;
}
int main(void) {
    FILE *fp=fopen("firmware/WIFI_RAM_CODE_soc1_0_1_1.bin","rb");
    assert(fp && fread(data,1,sizeof data,fp)==sizeof data); fclose(fp);
    struct gen4m_region r[3];
    assert(!gen4m_prepare((struct firmware_blob){data,sizeof data},ram,sizeof ram,r));
    struct trace t={.seq=254};
    struct soc1_hif h={&t,submit,result,now,254};
    assert(!soc1_download(&h,r,100) && t.frames==11 && t.acks==3 && t.bytes==0x3630);
    for(unsigned i=1;i<=11;i++) {
        t=(struct trace){.fail=i,.seq=h.sequence};
        assert(soc1_download(&h,r,100)<0 && t.frames==i);
    }
    for(unsigned i=1;i<=9;i++) if(i!=7 && i!=8) {
        t=(struct trace){.bad=i,.seq=h.sequence};
        assert(soc1_download(&h,r,100)<0 && t.frames==1);
    }
    t=(struct trace){.seq=h.sequence};
    assert(soc1_download(&h,r,3)<0 && t.frames==3);
    r[2].length++;
    assert(soc1_download(&h,r,100)<0 && t.frames==3);
    puts("PASS SOC1 3 config ACKs, 8 data frames, sequence wrap, failures and deadline");
}
