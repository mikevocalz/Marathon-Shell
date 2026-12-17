#include "scan-service.h"
#include <string.h>
int r1_scan_step(struct scan_worker *w){
    if(!w || !w->endpoint || !w->radio || !w->radio->bus) return -1;
    struct scan_endpoint *e=w->endpoint;
    struct soc1_axi *a=w->radio->bus;
    uint64_t now=scan_time();
    if(!now || !w->radio->ready || !a->bound || !a->owned ||
       a->owned(a->context)!=1 || !a->now || a->poisoned ||
       !w->region.count || (w->region.band5 && !w->caps.band5)){
        __atomic_store_n(&e->heartbeat,0,__ATOMIC_RELEASE);
        return -1;
    }
    __atomic_store_n(&e->heartbeat,now,__ATOMIC_RELEASE);
    if(!scan_claim(e,SCAN_REQUEST,SCAN_BUSY)) return 0;
    struct soc1_networks result={0};
    int rc=-1;
    if(now>=w->next_scan){
        uint64_t us=a->now(a->context);
        if(us<=UINT64_MAX-7000000){
            w->next_scan=now+2000;
            rc=soc1_discover_channels(w->radio,++w->token,&w->region,us+7000000,&result,w->wait_us);
        }
    }
    e->result=result;
    __atomic_store_n(&e->heartbeat,scan_time(),__ATOMIC_RELEASE);
    if(!scan_claim(e,SCAN_BUSY,rc?SCAN_ERROR:SCAN_RESULTS)){
        memset(&e->result,0,sizeof e->result);
        if(!scan_claim(e,SCAN_CANCEL,SCAN_IDLE)) return -1;
    }
    return rc?0:1;
}
