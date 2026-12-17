/* Read the same startup map as the driver without binding either pool. */
#include "qnx-memory.h"
#include <libfdt.h>
#include <stdio.h>
#include <errno.h>
#include <sys/syspage.h>
#include <string.h>
#include "../../../../physical/startup/radio-emi.h"
static void report_emi(void) {
    const char *p=(const char *)SYSPAGE_ENTRY(typed_strings);
    size_t n=SYSPAGE_ENTRY_SIZE(typed_strings);
    while(n>=8) {
        uint32_t tag;
        memcpy(&tag,p,4);
        if(!tag) break;
        const char *end=memchr(p+4,0,n-4);
        if(!end) break;
        if(tag==R1_EMI_TAG && end==p+6) {
            static const char *const labels[]={"match","absent","conflict","unreadable"};
            if(!memcmp(p+4,"--",2)) puts("EMI monitor skipped");
            else if(p[4]>='0' && p[4]<='3' && p[5]>='0' && p[5]<='3')
                printf("EMI shared %s, Wi-Fi %s\n",labels[p[4]-'0'],labels[p[5]-'0']);
            return;
        }
        size_t step=((size_t)(end-p)+4)&~(size_t)3;
        if(step>n) break;
        p+=step;n-=step;
    }
}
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
    report_emi();
    return soc1_memory_close(&m)!=0;
}
