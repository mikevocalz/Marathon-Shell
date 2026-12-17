/* Read the same startup map as the driver without binding either pool. */
#include "qnx-memory.h"
#include <libfdt.h>
#include <stdio.h>
#include <errno.h>
int main(void) {
    struct soc1_memory m={0};
    int rc=soc1_memory_open(&m);
    if(rc) {
        if(rc==EADDRINUSE) puts("Radio memory overlaps QNX memory");
        else printf("Radio layout unavailable (%d)\n",rc);
        return 1;
    }
    printf("Boot tree: %u bytes\n",(unsigned)fdt_totalsize(m.tree));
    printf("Radio and BTIF nodes verified\nShared 4 MiB: 0x%llx\nWi-Fi 3 MiB: 0x%llx\n",
           (unsigned long long)m.radio.shared,(unsigned long long)m.radio.wifi);
    puts("No overlap with QNX system RAM");
    return soc1_memory_close(&m)!=0;
}
