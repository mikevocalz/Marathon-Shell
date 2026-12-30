#include "msdc.h"

/* MT6765 ComboA register offsets. By default only SEND_EXT_CSD and READ_SINGLE_BLOCK
 * are issued. The OS must own this host. No clock, pin, DMA or reset changes.
 */
enum {
  CFG = 0,
  PS = 8,
  INT_STATUS = 12,
  INT_ENABLE = 16,
  FIFO = 20,
  RX = 28,
  SDC_CFG = 48,
  CMD = 52,
  ARG = 56,
  STS = 60,
  RESP = 64,
  BLOCKS = 80,
  DMA_CFG = 156,
  CMD_READY = 1 << 8,
  DONE = 1 << 12,
  ERRORS = 0xc600,
  PIO = 8,
  READY = 1 << 7
};
struct request {
  const struct r1_bus *bus;
  struct r1_report *report;
  uint64_t start;
};
static int transfer(void *context, uint32_t lba, uint8_t data[512],const uint8_t *src) {
#ifndef MARATHON_INTERNAL
  if(src) return 0;
#endif
  struct request *r = context;
  const struct r1_bus *bus = r->bus;
  struct r1_report *report = r->report;
  void *ctx = bus->ctx;
  uint32_t (*get)(void *, unsigned) = bus->get;
  void (*put)(void *, unsigned, uint32_t) = bus->put;
  int ext = !report->reads;
  uint32_t cfg = get(ctx, CFG);
  report->result = R1_NO_HOST;
  if ((cfg & (1 | 4 | READY)) != (1 | READY) ||
      (get(ctx, SDC_CFG) & 0x30000) != 0x20000)
    return 0;
  report->result = R1_BUSY;
  if (get(ctx, INT_ENABLE) || (get(ctx, STS) & 3) || (get(ctx, DMA_CFG) & 1) ||
      (get(ctx, FIFO) & 0x80ff00ffu) || !(get(ctx, PS) & (1u << 16)) ||
      (get(ctx, INT_STATUS) & (CMD_READY | DONE | ERRORS)))
    return 0;
  if (!ext && lba >= report->sectors)
    return 0;
  uint64_t start = bus->us(ctx);
  report->result = R1_CLOCK;
  if (start == UINT64_MAX || start < r->start || start - r->start > 750000)
    return 0;
  uint32_t blocks = get(ctx, BLOCKS), arg = get(ctx, ARG);
  if (!(cfg & PIO))
    put(ctx, CFG, cfg | PIO);
  if (!(get(ctx, CFG) & PIO)) {
    report->result = R1_NO_HOST;
    return 0;
  }
  put(ctx, BLOCKS, 1);
  put(ctx, ARG, lba);
  put(ctx, CMD, (512u << 16) | (1u << 11) | (1u << 7) | (src ? (1u<<13)|24u : ext ? 8u : 17u));
  unsigned filled = 0;
  report->result = R1_TIMEOUT;
  for (unsigned poll = 0; poll < 200000; ++poll) {
    uint32_t status = get(ctx, INT_STATUS);
    if (status & ERRORS) {
      report->result = R1_TRANSFER;
      break;
    }
    if ((poll & 63) == 0) {
      uint64_t now = bus->us(ctx);
      if (now == UINT64_MAX || now < start || now - r->start > 750000) {
        report->result = R1_CLOCK;
        break;
      }
      if (now - start > (src?500000:50000))
        break;
    }
    if (!(status & CMD_READY))
      continue;
    /* R1 error flags, including switch error. */
    if (get(ctx, RESP) & 0xfdffa080u) {
      report->result = R1_RESPONSE;
      break;
    }
    if(src) {
      unsigned tx=(get(ctx,FIFO)>>16)&255;
      if(tx>128 || (status&DONE && filled!=512)) {report->result=R1_FIFO; break;}
      if(!tx && filled<512) {
        for(int i=0;i<32;i++,filled+=4) {
          const uint8_t *p=src+filled;
          put(ctx,24,p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24));
        }
      }
      if(!(get(ctx,PS)&65536) || tx) continue;
    }
    unsigned bytes = get(ctx, FIFO) & 255;
    if(src && bytes) {report->result=R1_FIFO;break;}
    if (bytes > 128 || bytes > 512 - filled) {
      report->result = R1_FIFO;
      break;
    }
    while (bytes >= 4) {
      uint32_t word = get(ctx, RX);
      for (int i = 0; i < 4; ++i)
        data[filled++] = (uint8_t)(word >> (8 * i));
      bytes -= 4;
    }
    if (filled == 512 && (status & DONE) && !(get(ctx, STS) & 3)) {
      if (get(ctx, INT_STATUS) & ERRORS) {
        report->result = R1_TRANSFER;
        break;
      }
      ++report->reads;
      report->result = R1_OK;
      break;
    }
  }
  /* A stuck transfer is never reset, retried or switched to DMA in flight. */
  if (!(get(ctx, STS) & 3) && !(get(ctx, DMA_CFG) & 1) &&
      !(get(ctx, FIFO) & 0x80ff00ffu) && (get(ctx, PS) & (1u << 16)) &&
      report->result == R1_OK) {
    put(ctx, INT_STATUS, get(ctx, INT_STATUS) & (CMD_READY | DONE | ERRORS));
    put(ctx, ARG, arg);
    put(ctx, BLOCKS, blocks);
    if (!(cfg & PIO))
      put(ctx, CFG, cfg);
  } else if (report->result == R1_OK)
    report->result = R1_BUSY;
  return report->result == R1_OK;
}

static int read_block(void *ctx,uint32_t lba,uint8_t data[512]) {
  return transfer(ctx,lba,data,NULL);
}
static void probe(const struct r1_bus *bus, struct r1_report *out, struct r1_calibration *cal,
                  uint8_t *address) {
  if (!out)
    return;
  *out = (struct r1_report){.result = R1_NO_HOST, .scan = R1_IO};
  if (!bus || !bus->get || !bus->put || !bus->us)
    return;
  struct request r = {bus, out, bus->us(bus->ctx)};
  uint8_t ext[512];
  if (!read_block(&r, 0, ext))
    return;
  out->result = R1_CARD;
  /* EXT_CSD_REV, PARTITION_ACCESS, DATA_SECTOR_SIZE, SEC_COUNT. */
  if (ext[192] < 6 || ext[192] > 8 || (ext[179] & 7) || ext[61])
    return;
  for (int i = 0; i < 4; ++i)
    out->sectors |= (uint32_t)ext[212 + i] << (8 * i);
  if (out->sectors <= 4194304 || out->sectors == UINT32_MAX)
    return;
  struct r1_media disk = {&r, out->sectors, read_block};
#ifdef R1_NVDATA_READ
  if (cal) {
    if (r1_read_factory_wifi(&disk,cal)) out->result=R1_LAYOUT;
    else if (address) {
      r1_read_factory_bluetooth(&disk,address);
      out->result=R1_OK;
    }
    return;
  }
#else
  (void)cal;
  (void)address;
#endif
#if defined(R1_OBSERVE_BLANK_ID) && R1_OBSERVE_BLANK_ID
  out->scan = r1_observe_media(&disk, &out->record, &out->header, &out->counters);
#else
  out->scan = r1_scan_media_detail(&disk, &out->record, &out->header);
#endif
  if (out->scan != R1_SCAN_OK && out->result == R1_OK)
    out->result = R1_LAYOUT;
}

void r1_probe_msdc(const struct r1_bus *bus, struct r1_report *out) {
  probe(bus,out,NULL,NULL);
}
#ifdef R1_NVDATA_READ
#include "../../src/devices/qnx/radio/calibration.h"
int r1_msdc_factory_radio(const struct r1_bus *bus,struct r1_calibration *cal,uint8_t address[6]) {
  if (!cal) return -1;
  *cal=(struct r1_calibration){0};
  if (address) for (unsigned i=0;i<6;i++) address[i]=0;
  struct r1_report report;
  probe(bus,&report,cal,address);
  return report.result==R1_OK ? 0 : -1;
}
int r1_msdc_factory_wifi(const struct r1_bus *bus,struct r1_calibration *cal) {
  return r1_msdc_factory_radio(bus,cal,NULL);
}
#endif
#ifdef MARATHON_INTERNAL
#include "internal.h"
#include <string.h>
#include <zlib.h>
enum { FIRST=18841600, RESERVED=4096, LENGTH=11*4096 };
static int block(struct internal *d,uint32_t n,void *dst,const void *src) {
  if(!d || !d->valid || n>=LENGTH || (src && n<RESERVED)) return 0;
  struct request req={&d->bus,&d->report,d->bus.us(d->bus.ctx)};
  if(!transfer(&req,FIRST+n,dst,src)) d->valid=0;
  return d->valid;
}
int internal_read(struct internal *d,uint32_t n,void *dst) {
  return dst && block(d,n,dst,NULL);
}
int internal_write(struct internal *d,uint32_t n,const void *src) {
  return src && block(d,n,NULL,src);
}
int internal_open(struct internal *d,const struct r1_bus *bus) {
  if(!d) return 0;
  /* A rejected reopen revokes the old controller before returning. */
  d->valid=0;
  if(!bus || !bus->get || !bus->put || !bus->us) return 0;
  *d=(struct internal){.bus=*bus};
  struct request r={&d->bus,&d->report,bus->us(bus->ctx)};
  uint8_t ext[512];
  /* No volatile card cache, packed commands, queue mode or non-user area. */
  if(!read_block(&r,0,ext) || ext[192]<6 || ext[192]>8 ||
     (ext[179]&7) || ext[61] || ext[33] || ext[15] || ext[30]) return 0;
  for(int i=0;i<4;i++) d->report.sectors|=(uint32_t)ext[212+i]<<(8*i);
  struct r1_media media={&r,d->report.sectors,read_block};
  if(!marathon_layout(&media)) return 0;
  uint8_t marker[512]="MR1MV001", actual[512];
  marker[8]=5; marker[12]=1;
  uint32_t crc=crc32(0,marker,508);
  for(int i=0;i<4;i++) marker[508+i]=(uint8_t)(crc>>(8*i));
  for(int i=0;i<2;i++)
    if(!read_block(&r,FIRST+i,actual) || memcmp(marker,actual,512)) return 0;
  d->valid=1; return 1;
}
#endif
