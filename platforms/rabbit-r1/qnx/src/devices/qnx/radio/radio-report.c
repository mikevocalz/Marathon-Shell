/* Read the boot FDT published by startup. No peripheral access or writes. */
#include "resources.h"
#include <sys/syspage.h>
#include <sys/mman.h>
#include <libfdt.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
static const char *name_of(const struct asinfo_entry *a) {
    const char *strings=(const char *)SYSPAGE_ENTRY(strings);
    size_t n=SYSPAGE_ENTRY_SIZE(strings);
    if(a->name>=n || !memchr(strings+a->name,0,n-a->name)) return "";
    return strings+a->name;
}
static int intersects(uint64_t start,uint64_t bytes,unsigned count) {
    for(unsigned i=0;i<count;i++) {
        const struct asinfo_entry *a=SYSPAGE_ARRAY_IDX(asinfo,i);
        if(!strcmp(name_of(a),"sysram") && start<=a->end && a->start<start+bytes) return 1;
    }
    return 0;
}
int main(void) {
    unsigned stride=SYSPAGE_ELEMENT_SIZE(asinfo);
    if(stride<sizeof(struct asinfo_entry)) {puts("Invalid QNX memory map");return 1;}
    unsigned count=SYSPAGE_ENTRY_SIZE(asinfo)/stride;
    const struct asinfo_entry *tree=NULL;
    for(unsigned i=0;i<count;i++) {
        const struct asinfo_entry *a=SYSPAGE_ARRAY_IDX(asinfo,i);
        if(strcmp(name_of(a),"fdt")) continue;
        if(tree) {puts("Multiple boot trees");return 1;}
        tree=a;
    }
    if(!tree) {puts("QNX did not publish the boot tree");return 1;}
    if(tree->end<tree->start || tree->end-tree->start>=2097152 || tree->start%8) {
        puts("Invalid boot tree range");return 1;
    }
    size_t size=tree->end-tree->start+1;
    const void *dt=mmap_device_memory(NULL,size,PROT_READ,0,tree->start);
    if(dt==MAP_FAILED) {printf("Boot tree read failed (%d)\n",errno);return 1;}
    if(fdt_check_full(dt,size)) {puts("Boot tree validation failed");return 1;}
    printf("Boot tree: %u bytes\n",(unsigned)fdt_totalsize(dt));
    struct soc1_resources r;
    if(soc1_resources(dt,size,&r)) {
        printf("Radio node: %s\n",fdt_path_offset(dt,"/wifi@18000000")<0?"missing":"present");
        puts("Radio memory layout not verified");
        return 1;
    }
    printf("Radio and BTIF nodes verified\nShared 4 MiB: 0x%llx\nWi-Fi 3 MiB: 0x%llx\n",
           (unsigned long long)r.shared,(unsigned long long)r.wifi);
    puts(intersects(r.shared,4194304,count)||intersects(r.wifi,3145728,count)?
         "Conflict with QNX system RAM":"No overlap with QNX system RAM");
    return 0;
}
