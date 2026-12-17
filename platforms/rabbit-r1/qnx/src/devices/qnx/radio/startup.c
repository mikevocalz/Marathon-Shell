#include "startup.h"
/* connac_bus2chip_cr_mapping translates chip address 0x81021140
 * to Wi-Fi aperture offset 0xc1140. SOC1 needs both N9 ready bits. */
enum { SYNC=0xc1140/4, READY=6 };
static int fail(struct soc1_startup *s) {
    s->bus->poisoned=1;
    return -1;
}
int soc1_boot_n9(struct soc1_startup *s,const struct gen4m_region parts[3],
                 int delay,uint64_t end) {
    if(!s || s->attempted || s->ready || !s->wifi || s->bytes!=0x100000 ||
       ((uintptr_t)s->wifi&3) || !s->bus || !s->hif ||
       s->hif->ctx!=s->bus || s->bus->pdma!=s->wifi+0x4000/4 ||
       !s->bus->prepared || !s->bus->bound || s->bus->poisoned ||
       !s->bus->owned || !s->bus->now || !parts || (delay!=0 && delay!=1)) return -1;
    struct soc1_axi *a=s->bus;
    s->attempted=1;
    if(a->owned(a->context)!=1 || a->now(a->context)>=end ||
       (s->wifi[SYNC]&READY)==READY) return fail(s);
    if(soc1_download(s->hif,parts,end) || soc1_start_n9(s->hif,delay,end))
        return fail(s);
    for(unsigned i=0;i<1000000;i++) {
        if(a->owned(a->context)!=1 || a->now(a->context)>=end) return fail(s);
        uint32_t v=s->wifi[SYNC];
        if(v==UINT32_MAX) return fail(s);
        if((v&READY)==READY) {
            s->ready=1;
            return 0;
        }
    }
    return fail(s);
}
