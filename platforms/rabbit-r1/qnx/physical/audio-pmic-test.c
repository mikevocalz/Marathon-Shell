#include "pmic-fixture.h"
static void *client(void *arg){
  unsigned shift=(unsigned)(uintptr_t)arg;
  for(unsigned n=0;n<500;n++) assert(!r1_codec_write(NULL,0x228a,31u<<shift,(n&31)<<shift));
  return NULL;
}
int main(int argc,char **argv){
  reg[10]=0x5710;reg[0x24]=10;reg[0x219e]=0x1312;reg[0x228a]=0x8000;
  assert(r1_codec_write(NULL,0x20,1,1) && r1_codec_write(NULL,0x2289,1,1));
  assert(r1_codec_write(NULL,0x228a,0,0) && r1_codec_write(NULL,0x228a,1,2));
  assert(r1_codec_trim(NULL,0x219e)==0x1312 && r1_codec_trim(NULL,0x24)<0);
  if(argc==2){
    timeout=!strcmp(argv[1],"timeout");busy=!strcmp(argv[1],"busy");bad=!strcmp(argv[1],"bad");
    if(!strcmp(argv[1],"id")) reg[10]=0;
    assert(r1_codec_write(NULL,0x228a,31,10)<0);
    assert(writes==(timeout||bad?1u:0u));
    if(timeout){timeout=0;assert(r1_codec_trim(NULL,0x219e)<0 && !pending);}
    return 0;
  }
  reg[0x07ac]=0x12;reg[0x221e]=0x50;reg[0x2194]=0x100;reg[0x208c]=0x166;
  assert(!r1_codec_power(NULL,1) && r1_codec_power(NULL,1));
  assert(reg[0x07ac]==0x2012 && reg[0x221e]==0x40 && reg[0x2194]==0x101 && reg[0x208c]==0x100);
  assert(!r1_codec_power(NULL,0) && r1_codec_power(NULL,0));
  assert(reg[0x07ac]==0x12 && reg[0x221e]==0x50 && reg[0x2194]==0x100 && reg[0x208c]==0x166);
  assert(writes==8 && r1_codec_write(NULL,0x07ac,65535,0));
  writes=0;
  pthread_t a,b;
  assert(!pthread_create(&a,NULL,client,NULL) && !pthread_create(&b,NULL,client,(void*)7));
  for(unsigned i=0;i<500;i++) (void)r1_key_event(20*i);
  assert(!pthread_join(a,NULL) && !pthread_join(b,NULL));
  assert(writes==1000 && !pending && reg[0x228a]==(0x8000|(19<<7)|19));
  puts("PASS WACS2 serialized 1000 masked codec updates with 500 key and battery polls");
  return 0;
}
