#include "r1-wmt.h"
#include <string.h>
_Static_assert(sizeof(struct r1_patch)==264, "WMT record layout");
static const struct {
  const char *name;
  size_t length;
  uint8_t type, destination[3];
} files[] = {
  {"soc1_0_ram_mcu_1_1_hdr.bin",105916,4,{0,0,240}},
  {"soc1_0_ram_bt_1_1_hdr.bin",571053,0,{0,8,240}},
  {"soc1_0_ram_wifi_1_1_hdr.bin",196216,3,{0,20,240}},
  {"soc1_0_patch_mcu_1_1_hdr.bin",26574,1,{192,1,0}}
};
int r1_wmt_patch(unsigned i, const uint8_t *p, size_t n, struct r1_patch *out) {
  if (!out || !p || i>=sizeof(files)/sizeof(files[0]) || n!=files[i].length)
    return -1;
  static const uint8_t rev[] = {'A','L','P','S',138,0,138,0,17};
  if (memcmp(p+16,rev,sizeof(rev)) || memcmp(p+25,files[i].destination,3))
    return -1;
  if (i<3 && (p[28] || p[29] || p[30] || p[31]!=files[i].type)) return -1;
  struct r1_patch record={0};
  record.number=files[i].type;
  memcpy(record.address+1,p+25,3);
  memcpy(record.name,files[i].name,strlen(files[i].name)+1);
  *out=record;
  return 0;
}
#ifdef R1_WMT_TEST
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
  for (unsigned i=0;i<4;++i) {
    FILE *f=fopen(files[i].name,"rb");
    size_t n=files[i].length;
    uint8_t *p=malloc(n);
    assert(f && p && fread(p,1,n,f)==n && fgetc(f)==EOF);
    fclose(f);
    struct r1_patch r;
    assert(!r1_wmt_patch(i,p,n,&r));
    assert(!strcmp(r.name,files[i].name) && !r.address[0]);
    assert(r1_wmt_patch(i,p,n-1,&r) && r1_wmt_patch(4,p,n,&r));
    for (unsigned j=16;j<(i==3?28:32);++j) {
      p[j]^=1; assert(r1_wmt_patch(i,p,n,&r)); p[j]^=1;
    }
    printf("%s record %u OK\n",r.name,r.number);
    free(p);
  }
}
#endif
