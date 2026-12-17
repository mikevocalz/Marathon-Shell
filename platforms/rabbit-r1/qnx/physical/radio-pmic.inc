#include "radio-pmic.h"
/* Rabbit mt6765.c consys_hw_vcn18_ctrl, MT6357 regulator tables.
 * VCN33_BT is the shared supply. VCN33_WIFI must remain untouched.
 * Share WACS2 serialization and fenced writes with the codec. */
enum { V18=0x1a58, V18_STATUS=0x1a66, V33=0x1b1c, V33_WIFI=0x1b2a,
       V33_STATUS=0x1b2c, V33_SELECT=0x1c1c, V33_MASK=0x300, MV3300=0x100 };
static int radio_read(unsigned addr) {
  int value=read_pmic(addr);
  if(value==STOPPED) stopped=1;
  return value==0xffff ? RETRY_LATER : value;
}
static int radio_change(unsigned addr,unsigned mask,unsigned expected,unsigned want) {
  int value=radio_read(addr);
  if(value<0 || ((unsigned)value&mask)!=expected) return -1;
  if(expected==want) return 0;
  int status=codec_update(addr,mask,want,(unsigned)value);
  if(status==STOPPED) stopped=1;
  return status;
}
static int radio_wait(unsigned addr,int on) {
  for(unsigned i=0;i<128;i++) {
    int value=radio_read(addr);
    if(value<0) break;
    if((value>>15)==on) return 0;
  }
  return -1;
}
static int radio_idle(unsigned addr,unsigned mask) {
  int value=radio_read(addr);
  return value>=0 && !(value&mask);
}
static int radio_release(unsigned stage,unsigned selector) {
  if(!radio_idle(V33_WIFI,1)) return -1;
  if(stage>=3 && (radio_change(V33,1,1,0) || radio_wait(V33_STATUS,0))) return -1;
  if(stage>=2 && (!radio_idle(V33_STATUS,0x8000) ||
                  radio_change(V33_SELECT,V33_MASK,MV3300,selector))) return -1;
  return radio_change(V18,1,1,0) || radio_wait(V18_STATUS,0) ? -1 : 0;
}
int r1_radio_rails(int enable) {
  static int active,retired;
  static unsigned selector;
  if((enable!=0 && enable!=1) || pthread_mutex_lock(&wrapper_lock)) return -1;
  int result=-1;
  if(retired || stopped || active==enable || !connect_wrapper() ||
     load_reg(WACS2_EN)!=1 || load_reg(INIT_DONE2)!=1 ||
     (radio_read(SWCID)>>8)!=0x57) goto done;
  if(!enable) {
    result=radio_release(3,selector);
    if(result) retired=1;
    else active=0;
    goto done;
  }
  int initial=radio_read(V33_SELECT);
  if(initial<0 || !radio_idle(V18,1) || !radio_idle(V33,1) ||
     !radio_idle(V33_WIFI,1) || !radio_idle(V18_STATUS,0x8000) ||
     !radio_idle(V33_STATUS,0x8000)) goto done;
  selector=(unsigned)initial&V33_MASK;
  retired=1; /* Never retry a write with ambiguous completion. */
  if(radio_change(V18,1,0,1)) goto done;
  unsigned stage=1;
  if(radio_wait(V18_STATUS,1) || !radio_idle(V33_WIFI,1) ||
     !radio_idle(V33,1) || !radio_idle(V33_STATUS,0x8000)) goto undo;
  if(radio_change(V33_SELECT,V33_MASK,selector,MV3300)) goto done;
  stage=2;
  if(!radio_idle(V33_WIFI,1)) goto undo;
  if(radio_change(V33,1,0,1)) goto done;
  stage=3;
  if(radio_wait(V33_STATUS,1)) goto undo;
  active=1;
  retired=result=0;
  goto done;
undo:
  if(!stopped && !radio_release(stage,selector)) retired=0;
done:
  pthread_mutex_unlock(&wrapper_lock);
  return result;
}
