#pragma once
#include "radio-emi.h"
#include "../../src/devices/qnx/radio/resources.h"
/* Include in the R1 BSP after startup.h and libfdt.h. Call after EL1
 * normalization with the original loader tree. Never issue an SMC in QEMU. */
static void r1_report_emi(const void *dt,size_t bytes) {
    struct soc1_resources r;
    if(soc1_resources(dt,bytes,&r)) return;
#if defined(R1_EMI_STARTUP) && !defined(R1_PSCI_VM)
    int node=fdt_path_offset(dt,"/psci"),n;
    const char *method=fdt_getprop(dt,node,"method",&n);
    if(!method || n!=4 || memcmp(method,"smc",4)) return;
    char result[]="00";
    result[0]+=(int)r1_emi_observe(r.shared,4194304);
    result[1]+=(int)r1_emi_observe(r.wifi,3145728);
    add_typed_string(R1_EMI_TAG,result);
#else
    add_typed_string(R1_EMI_TAG,"--");
#endif
}
