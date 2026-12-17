#include "radio-pmic.h"
#define store_reg fixture_store
#include "pmic-fixture.h"
#undef store_reg
static unsigned fail,trace[8];
void store_reg(unsigned r,uint32_t v) {
  fixture_store(r,v);
  if(r!=0xc20 || !(v>>31)) return;
  unsigned addr=((v>>16)&32767)*2;
  assert(writes<=8);
  trace[writes-1]=addr;
  if(addr==0x1a58 && fail!=18) reg[0x1a66]=(reg[addr]&1)<<15;
  if(addr==0x1b1c && fail!=33) reg[0x1b2c]=(reg[addr]&1)<<15;
}
int main(int argc,char **argv) {
  reg[10]=0x5710;
  reg[0x1a58]=0xb000;reg[0x1b1c]=0x2000;reg[0x1c1c]=0x82a1;
  assert(r1_radio_rails(2) && r1_radio_rails(0) && !writes);
  if(argc>1) {
    if(!strcmp(argv[1],"timeout")) timeout=1;
    else bad=1;
    assert(r1_radio_rails(1) && writes==1);
    timeout=bad=0;
    assert(r1_radio_rails(1) && writes==1);
    return 0;
  }
  unsigned conflicts[]={0x1a58,0x1b1c,0x1b2a,0x1a66,0x1b2c,0x1c1c,10};
  for(unsigned i=0;i<7;i++) {
    unsigned *p=reg+conflicts[i],save=*p;
    *p=i<3?1:i<5?0x8000:0xffff;
    assert(r1_radio_rails(1) && !writes);
    *p=save;
  }
  for(fail=18;fail<=33;fail+=15) {
    writes=0;
    assert(r1_radio_rails(1) && writes==(fail==18?2u:6u));
    assert(reg[0x1a58]==0xb000 && reg[0x1b1c]==0x2000 && reg[0x1c1c]==0x82a1);
  }
  fail=writes=0;
  assert(!r1_radio_rails(1) && r1_radio_rails(1) && writes==3);
  assert(reg[0x1a58]==0xb001 && reg[0x1b1c]==0x2001 && reg[0x1c1c]==0x81a1);
  assert(!r1_radio_rails(0) && r1_radio_rails(0) && writes==6);
  unsigned expected[]={0x1a58,0x1c1c,0x1b1c,0x1b1c,0x1c1c,0x1a58};
  assert(!memcmp(trace,expected,sizeof expected) && !pending && !reg[0x1b2a]);
  assert(reg[0x1a58]==0xb000 && reg[0x1b1c]==0x2000 && reg[0x1c1c]==0x82a1);
  puts("PASS MT6357 VCN18, shared VCN33, active rail rejection and rollback");
}
