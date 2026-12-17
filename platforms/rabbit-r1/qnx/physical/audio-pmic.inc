#include "audio-pmic.h"
#include <pthread.h>
static pthread_mutex_t wrapper_lock=PTHREAD_MUTEX_INITIALIZER;
static int codec_failed;
static int codec_enter(void) {
  if (pthread_mutex_lock(&wrapper_lock)) return -1;
  if (!stopped && !codec_failed && connect_wrapper() &&
      load_reg(WACS2_EN)==1 && load_reg(INIT_DONE2)==1) {
    int id=read_pmic(SWCID);
    if (id>=0 && (id>>8)==0x57) return 0;
    if (id==STOPPED) stopped=1;
  }
  pthread_mutex_unlock(&wrapper_lock);
  return -1;
}
static int codec_exit(int status) {
  if (status==STOPPED) stopped=1;
  if (status<0) codec_failed=1;
  pthread_mutex_unlock(&wrapper_lock);
  return status;
}
int r1_codec_trim(void *ctx,unsigned reg) {
  (void)ctx;
  if (reg!=0x219e || codec_enter()) return -1;
  return codec_exit(read_pmic(reg));
}
static int codec_address(unsigned r) {
  if (r&1) return 0;
  if ((r>=0x20b4 && r<=0x20bc) || (r>=0x2108 && r<=0x2112) ||
      (r>=0x2208 && r<=0x2216) || (r>=0x2218 && r<=0x221e)) return 1;
  switch(r) {
    case 0x2116: case 0x211a: case 0x2134: case 0x2146: case 0x2148:
    case 0x214c: case 0x2188: case 0x218a: case 0x218e: case 0x2198:
    case 0x2220: case 0x2222: case 0x2288: case 0x228a: return 1;
    default: return 0;
  }
}
static int codec_update(unsigned reg,unsigned mask,unsigned value,unsigned old){
  unsigned word=((unsigned)old&~mask)|value;
  for (unsigned i=0;i<1024;i++) {
    uint32_t state=load_reg(RDATA);
    if (!(state&INITIALIZED) || state==UINT32_MAX) return STOPPED;
    if (state&(REQUEST|FSM)) continue;
    store_reg(CMD,0x80000000u|((reg>>1)<<16)|word);
    /* Read through the same wrapper to fence the write. A timeout after
     * issuing the command retires every client, including the key poller. */
    int check=read_pmic(reg);
    if (check<0) return STOPPED;
    return ((unsigned)check&mask)==value?0:RETRY_LATER;
  }
  return STOPPED;
}
int r1_codec_write(void *ctx,unsigned reg,unsigned mask,unsigned value) {
  (void)ctx;
  if (!codec_address(reg) || !mask || mask>65535 || (value&~mask) || codec_enter()) return -1;
  int old=read_pmic(reg);
  if (old<0) return codec_exit(old);
  return codec_exit(codec_update(reg,mask,value,(unsigned)old));
}

/* Preserve the initial XO, AUDGLB, clock square and NCP clock state.
 * Only the audio owner may make this transition. */
int r1_codec_power(void *ctx,int on) {
  static const struct {unsigned reg,mask,active;} steps[]={
    {0x07ac,0x2000,0x2000},{0x221e,16,0},{0x2194,1,1},{0x208c,0x66,0}
  };
  static unsigned saved[4],count;
  (void)ctx;
  if ((on!=0 && on!=1) || codec_enter()) return -1;
  if ((on && count) || (!on && count!=4)) {
    pthread_mutex_unlock(&wrapper_lock);
    return -1;
  }
  int failed=0;
  while (on ? count<4 : count>0) {
    unsigned i=on?count:count-1,reg=steps[i].reg,mask=steps[i].mask;
    int old=read_pmic(reg);
    if(old<0){failed=old;break;}
    if(on) saved[i]=(unsigned)old&mask;
    unsigned want=on?steps[i].active:saved[i];
    if(((unsigned)old&mask)!=want){
      int rc=codec_update(reg,mask,want,(unsigned)old);
      if(rc){failed=rc;break;}
    }
    if(on) ++count; else --count;
  }
  return codec_exit(failed);
}
