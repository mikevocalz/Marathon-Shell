#include "usb-restart.h"
#include "usb-console.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned regs[256], pos, out, writes;
static uint8_t rx[8], tx[64];
static int allow_restart, gate = 1;
int r1_model_clock(void) { return !gate; }
unsigned r1_model_read(unsigned o, unsigned width) {
  assert(!gate && o < 256);
  if (o == 0x20) { assert(width==1 && pos<8); return rx[pos++]; }
  return regs[o];
}
void r1_model_write(unsigned o, unsigned width, unsigned value) {
  assert(!gate && o < 256);
  writes++;
  if (o == 0x20) { assert(width==1 && out<64); tx[out++]=value; }
  else if (o == 2 || o == 10) regs[o] &= ~value;
  else regs[o]=value;
}
static void setup(unsigned type, unsigned op, unsigned v, unsigned idx, unsigned len) {
  uint8_t packet[8]={type,op,v,v>>8,idx,idx>>8,len,len>>8};
  memcpy(rx,packet,8);
  pos=out=0;
  regs[0x12]=1; regs[0x18]=8; regs[2]=1;
  assert(r1_usb_poll(allow_restart)!=LINK_REQUEST);
  assert(pos==8);
}
static enum r1_link ack(void) {
  regs[2]=1; regs[0x12]=0;
  return r1_usb_poll(allow_restart);
}
static void request(void) {
  setup(0x40,R1_USB_RESTART,R1_USB_TAG,R1_USB_INDEX,0);
}
static void query(void) {
  setup(0xc0,R1_USB_QUERY,0,0,sizeof(R1_USB_IDENT)-1);
  assert(out==sizeof(R1_USB_IDENT)-1 && !memcmp(tx,R1_USB_IDENT,out));
  assert(ack()==LINK_READY);
}
int main(void) {
  assert(r1_usb_poll(allow_restart)==LINK_CLOCK);
  gate=0;
  regs[0x60]=0x9c;
  assert(r1_usb_poll(allow_restart)==LINK_ROLE);
  regs[0x60]=0x98;
  assert(r1_usb_poll(allow_restart)==LINK_BUSY && !writes);
  regs[0x6c]=0x123; regs[14]=3;
  assert(r1_usb_poll(allow_restart)==LINK_WAIT && regs[1]==64 && !regs[14]);
  setup(0x80,6,256,0,8);
  assert(out==8 && tx[0]==18 && tx[7]==64);
  setup(0x80,6,512,0,65535);
  assert(out==18 && tx[13]==0);
  setup(0,5,19,0,0);
  assert(!regs[0] && ack()==LINK_CONNECTED && regs[0]==19);
  setup(0,9,1,0,0);
  assert(ack()==LINK_READY);
#ifdef R1_USB_CONSOLE
  r1_console_tick(12345,0);
  setup(0xc0,R1_CONSOLE_QUERY,0,0,64);
  assert(out==64 && tx[4]==12 && !memcmp(tx+8,R1_CONSOLE_ID,sizeof R1_CONSOLE_ID));
  assert(ack()==LINK_READY);
  for(unsigned i=0;i<33;i++) r1_console_log("Radio ready");
  setup(0xc0,R1_CONSOLE_READ,1,0,64);
  assert(out==64 && !tx[4] && !tx[8]);
  unsigned newest=tx[0];
  assert(ack()==LINK_READY);
  setup(0xc0,R1_CONSOLE_READ,newest,0,64);
  assert(out==64 && tx[4]==newest && !strcmp((char*)tx+8,"Radio ready"));
  assert(ack()==LINK_READY);
  setup(0xc0,R1_CONSOLE_QUERY,0,0,63);
  assert(!out && ack()==LINK_READY);
  setup(0x40,R1_CONSOLE_QUERY,0,0,0);
  assert(!out && ack()==LINK_READY);
  allow_restart=1;
  query();
  setup(0xc0,R1_CONSOLE_QUERY,0,0,64);
  assert(ack()==LINK_READY);
  request();assert(ack()==LINK_READY);
  allow_restart=0;
#endif
  /* An identification-only session cannot authorize a restart. */
  query(); request(); assert(ack()==LINK_READY);
  query(); allow_restart=1;
  request(); assert(ack()==LINK_READY);
  query();
  setup(0x40,R1_USB_RESTART,R1_USB_TAG,0,0);
  assert(ack()==LINK_READY);
  query(); request(); regs[10]=4;
  assert(ack()==LINK_WAIT);
  setup(0,5,19,0,0); /* Address ACK coincides with SET_CONFIGURATION. */
  setup(0,9,1,0,0); assert(ack()==LINK_READY);
  query(); request();
  regs[2]=1; regs[0x12]=8;
  assert(r1_usb_poll(allow_restart)==LINK_READY && regs[2]);
  regs[0x12]=0;
  assert(r1_usb_poll(allow_restart)==LINK_REQUEST && ack()==LINK_READY);
  query(); request();
  regs[10]=0x20;
  assert(ack()==LINK_ROLE);
  assert(ack()==LINK_WAIT && ack()==LINK_WAIT);
  setup(0,5,19,0,0); assert(ack()==LINK_CONNECTED);
  setup(0,9,1,0,0); assert(ack()==LINK_READY);
  query(); request();
  regs[0x60]=0x9c;
  assert(ack()==LINK_ROLE);
  regs[0x60]=0x98;
  assert(ack()==LINK_BUSY);
  regs[1]=regs[0]=0; regs[14]=3;
  assert(ack()==LINK_WAIT);
  r1_usb_close();
  assert(!regs[0] && !regs[1] && regs[14]==3);
  puts("USB EP0 model passed, including wrong index, disconnect, reset and single completion");
}
