/* Private RAM image only. EP0, polled, full speed, no DMA or host mode.
 * System owns EP0. Only the explicit restart window authorizes restart. */
#include "usb-restart.h"
#include <string.h>
#ifdef R1_USB_CONSOLE
#include "usb-console.h"
#endif
#if defined(R1_USB_MODEL) && !defined(R1_PHYSICAL)
#include <stddef.h>
extern unsigned r1_model_read(unsigned offset, unsigned width);
extern void r1_model_write(unsigned offset, unsigned width, unsigned value);
extern int r1_model_clock(void);
#define read8(o) r1_model_read(o, 1)
#define read16(o) r1_model_read(o, 2)
#define write8(o,v) r1_model_write(o, 1, v)
#define write16(o,v) r1_model_write(o, 2, v)
#define clocked() r1_model_clock()
#elif defined(R1_PHYSICAL) && defined(R1_USB_RESTART_ARMED) && defined(__QNXNTO__) && defined(__aarch64__)
#include <sys/mman.h>
static volatile uint8_t *base;
static volatile uint32_t *infra, *top;
static void *map_page(uint64_t address, int access) {
  void *m = mmap_device_memory(NULL, 4096, PROT_NOCACHE | access, 0, address);
  return m == MAP_FAILED ? NULL : m;
}
static int clocked(void) {
  if (!infra) infra = map_page(0x10001000, PROT_READ);
  if (!top) top = map_page(0x10000000, PROT_READ);
  /* Rabbit clk-mt6765.c, CLK_IFR_ICUSB and CLK_TOP_USB_TOP_SEL. */
  if (!infra || !top || (infra[0x90/4] & (1u << 8)) ||
      (top[0x90/4] & 0x810000u) != 0x010000u) return 0;
  if (!base) base = map_page(0x11200000, PROT_READ | PROT_WRITE);
  return base != NULL;
}
static unsigned read8(unsigned o) { return base[o]; }
static unsigned read16(unsigned o) { return *(volatile uint16_t *)(base + o); }
static void write8(unsigned o, unsigned v) {
  base[o] = v;
  __asm__ volatile("dsb sy" ::: "memory");
}
static void write16(unsigned o, unsigned v) {
  *(volatile uint16_t *)(base + o) = v;
  __asm__ volatile("dsb sy" ::: "memory");
}
#else
#error Only the opt-in QNX ARM64 R1 build or the host model may use this controller
#endif

/* Rabbit usb20/mtk_musb_reg.h, indexed endpoint 0. */
enum { ADDR=0, POWER=1, TX_IRQ=2, BUS_IRQ=10, INDEX=14, TESTMODE=15,
       CSR=0x12, COUNT=0x18, FIFO=0x20, DEVCTL=0x60, HWVERS=0x6c };
enum { RX_READY=1, TX_READY=2, STALLED=4, END=8, SETUP_END=16,
       STALL=32, ACK_RX=64, ACK_SETUP=128, CONNECT=64 };
static struct {
  unsigned attached, power, index, address, pending, configured, queried;
} port;
void r1_usb_disarm(void) {
  port.queried=0;
  if(port.pending==R1_USB_RESTART) port.pending=0;
}
static int peripheral(void) {
  unsigned dev = read8(DEVCTL);
  return (dev & 0x9c) == 0x98; /* B device, valid VBUS, host mode clear */
}
void r1_usb_close(void) {
  if (port.attached && clocked() && peripheral()) {
    write8(POWER, port.power);
    write8(ADDR, 0);
    write8(INDEX, port.index);
  }
  memset(&port, 0, sizeof port);
}
static enum r1_link lost(enum r1_link error) {
  /* Do not touch registers once another owner or role is possible. */
  memset(&port, 0, sizeof port);
  return error;
}
static void reject(void) {
  port.queried = 0;
  write16(CSR, ACK_RX | STALL);
}
static void reply(const uint8_t *data, unsigned size, unsigned limit) {
  write16(CSR, ACK_RX);
  unsigned i;
  for (i=0; i<64 && (read16(CSR) & RX_READY); ++i) {}
  if (i == 64) { reject(); return; }
  for (i=0; i<size && i<limit; ++i) write8(FIFO, data[i]);
  write16(CSR, TX_READY | END);
}
static void setup(int allow_restart) {
  static const uint8_t device[] = {
    18,1,0x10,1,0,0,0,64, R1_TEST_VID & 255,R1_TEST_VID >> 8,
    R1_TEST_PID,0,R1_USB_VERSION & 255,R1_USB_VERSION >> 8,0,0,0,1};
  static const uint8_t config[] = {9,2,18,0,1,1,0,0x80,50,
                                  9,4,0,0,0,0xff,0,0,0};
  uint8_t b[8];
  if (read8(COUNT)!=8) { reject(); return; }
  for (unsigned i=0;i<8;i++) b[i]=read8(FIFO);
  unsigned op=(b[0]<<8)|b[1], v=b[2]|(b[3]<<8);
  unsigned idx=b[4]|(b[5]<<8), len=b[6]|(b[7]<<8);
  if (op==0x8006 && !idx && len && v==0x100)
    reply(device, sizeof device, len);
  else if (op==0x8006 && !idx && len && v==0x200)
    reply(config, sizeof config, len);
  else if (op==5 && v<128 && !idx && !len && !port.configured) {
    port.address=v;
    port.pending=5;
    write16(CSR, ACK_RX | END);
  } else if (op==9 && v<=1 && !idx && !len && read8(ADDR)) {
    port.configured=v;
    port.queried=0;
    write16(CSR, ACK_RX | END);
  } else if (op==0x8008 && !v && !idx && len==1)
    reply((uint8_t[]){port.configured},1,len);
  else if ((op==0x8000 || op==0x8100 || op==0x8200) && !v && !idx && len==2)
    reply((uint8_t[]){0,0},2,len);
#ifdef R1_USB_CONSOLE
  else if (port.configured && len==64 &&
           ((op==(0xc000 | R1_CONSOLE_QUERY) && !v && !idx) ||
            (op==(0xc000 | R1_CONSOLE_READ) && (v || idx)))) {
    uint8_t packet[64];
    port.queried=0;
    r1_console_frame(packet, v | ((uint32_t)idx<<16));
    reply(packet,sizeof packet,len);
  }
#endif
  else if (op==(0xc000 | R1_USB_QUERY) && port.configured && !v && !idx &&
           len==sizeof(R1_USB_IDENT)-1) {
    port.queried=allow_restart;
    reply((const uint8_t *)R1_USB_IDENT, len, len);
  } else if (allow_restart && op==(0x4000 | R1_USB_RESTART) && port.configured &&
             port.queried && v==R1_USB_TAG && idx==R1_USB_INDEX && !len) {
    port.queried=0;
    port.pending=R1_USB_RESTART;
    write16(CSR, ACK_RX | END);
  } else reject();
}

enum r1_link r1_usb_poll(int allow_restart) {
  if (!clocked()) return lost(LINK_CLOCK);
  if (!peripheral()) return lost(LINK_ROLE);
  if (!port.attached) {
    unsigned version=read16(HWVERS);
    if (!version || version==0xffff || read8(TESTMODE) ||
        (read8(POWER) & (CONNECT|0x0c))) return lost(LINK_BUSY);
    port.power=read8(POWER);
    port.index=read8(INDEX);
    port.attached=1;
    write8(INDEX, 0);
    write8(ADDR, 0);
    write8(POWER, (port.power & 1) | CONNECT);
    return LINK_WAIT;
  }
  if (read8(INDEX) || !(read8(POWER)&CONNECT)) return lost(LINK_BUSY);
  unsigned bus=read8(BUS_IRQ);
  if (bus & 0x24) { /* disconnect or bus reset */
    write8(BUS_IRQ, bus & 0x24);
    port.pending=port.queried=port.configured=0;
    if (bus & 0x20) { r1_usb_close(); return LINK_ROLE; }
    write8(ADDR, 0);
  }
  unsigned tx=read16(TX_IRQ)&1;
  unsigned csr=read16(CSR);
  /* Hold the completion bit until the status stage has finished. */
  if (port.pending && (csr & END) && !(csr & (SETUP_END|STALLED)))
    return port.configured ? LINK_READY : LINK_WAIT;
  if (tx) write16(TX_IRQ, 1);
  if (csr & (SETUP_END|STALLED)) {
    port.pending=port.queried=0;
    write16(CSR, (csr & SETUP_END) ? ACK_SETUP : 0);
  } else if (tx && port.pending && !(csr & TX_READY)) {
    unsigned done=port.pending;
    port.pending=0;
    if (done==5) write8(ADDR, port.address);
    if (allow_restart && done==R1_USB_RESTART) return LINK_REQUEST;
  }
  /* A subsequent setup may already be in the FIFO. */
  if ((csr & RX_READY) && !(csr & (SETUP_END|STALLED))) {
    port.pending=0;
    setup(allow_restart);
  }
  return port.configured ? LINK_READY : read8(ADDR) ? LINK_CONNECTED : LINK_WAIT;
}
