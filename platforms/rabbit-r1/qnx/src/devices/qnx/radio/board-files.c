#include "board-radio.h"
#include <stdio.h>
#include <stdlib.h>

#ifdef R1_RADIO_FILE_TEST
#define FW_DIR ""
#else
#define FW_DIR "/firmware/"
#endif

/* Load only the stock SOC1 E1 files. The board-start routine verifies
 * every digest before touching the radio. Private copies keep the bytes
 * stable across the initial reset and the last N9 acknowledgement. */
int soc1_board_load(struct soc1_board *b,const void *tree,size_t bytes,
                    const struct r1_bus *storage,const struct soc1_policy *policy,
                    uint64_t end) {
    static const struct {const char *name;size_t size;} stock[]={
        {FW_DIR "soc1_0_ram_mcu_1_1_hdr.bin",105916},
        {FW_DIR "soc1_0_ram_bt_1_1_hdr.bin",571053},
        {FW_DIR "soc1_0_ram_wifi_1_1_hdr.bin",196216},
        {FW_DIR "soc1_0_patch_mcu_1_1_hdr.bin",26574},
        {FW_DIR "WIFI_RAM_CODE_soc1_0_1_1.bin",639704},
        {FW_DIR "WMT_SOC.cfg",121}
    };
    if(!b || b->attempted || !tree || !storage || !soc1_policy_valid(policy) ||
       b->wmt_config.bytes || b->wmt_config.size || !b->dma.now ||
       b->dma.now(b->dma.context)>=end) return -1;
    struct firmware_blob files[6]={0};
    uint8_t *buffers[6]={0};
    int rc=-1;
    for(unsigned i=0;i<6;i++) {
        size_t length=stock[i].size;
        if(b->dma.now(b->dma.context)>=end) goto done;
        FILE *fp=fopen(stock[i].name,"rb");
        if(!fp) goto done;
        buffers[i]=malloc(length);
        int ok=buffers[i] && fread(buffers[i],1,length,fp)==length &&
               fgetc(fp)==EOF && !ferror(fp);
        if(fclose(fp) || !ok) goto done;
        files[i]=(struct firmware_blob){buffers[i],length};
    }
    b->wmt_config=files[5];
    rc=soc1_board_start(b,tree,bytes,storage,files,policy,end);
    b->wmt_config=(struct firmware_blob){0};
done:
    for(unsigned i=0;i<6;i++) free(buffers[i]);
    return rc;
}
