#pragma once
#include "sidekey.h"
#include "audio-pmic.h"
#include <pthread.h>
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static unsigned reg[0x2300],pending,writes,timeout,busy,bad;
int keypad(void){return 0xffff;}
int connect_wrapper(void){return 1;}
uint32_t load_reg(unsigned r){
  if(r==0x9c || r==0xa0) return 1;
  assert(r==0xc24);
  if(busy || (timeout && writes))return 0x00420000;
  return pending?0x00460000|reg[pending]:0x00400000;
}
void store_reg(unsigned r,uint32_t v){
  if(r==0xc28){assert(pending && v==1);pending=0;return;}
  assert(r==0xc20 && !pending);
  unsigned addr=((v>>16)&32767)*2;
  assert(addr<0x2300);
  if(v>>31){writes++;reg[addr]=(v&65535)^bad;}
  else pending=addr;
}
