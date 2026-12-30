#include "workers.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
static int pause_worker(struct r1_worker_control *c,unsigned us){
    struct timespec delay={0,(long)us*1000};
    while(!__atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)){
        if(!nanosleep(&delay,&delay)) return __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)?0:1;
        if(errno!=EINTR) return -1;
    }
    return 0;
}
int r1_run_audio(struct r1_worker_control *c,struct r1_audio_board *b,const void *tree,size_t n){
    if(!c || !b || __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)) return -1;
    struct audio_endpoint *e=audio_open(1);
    if(!e) return -1;
    /* Alerts still work when the app channel cannot be made. */
    struct pcm_channel *app=pcm_open(1);
    int rc=r1_audio_bind(b,tree,n,e);
    if(!rc){
        b->output.app=app;
        for(;;){
            if(r1_audio_step(&b->output)){rc=-1;break;}
            int next=pause_worker(c,b->output.kind?5000:50000);
            if(next<=0){rc=next;break;}
        }
        if(r1_audio_end(&b->output)) rc=-1;
        b->output.endpoint=NULL;
        b->output.app=NULL;
    }
    if(app){
        if(shm_unlink(R1_PCM_NODE)) rc=-1;
        if(munmap(app,sizeof(*app))) rc=-1;
    }
    if(shm_unlink(R1_SOUND_NODE)) rc=-1;
    if(munmap(e,sizeof(*e))) rc=-1;
    return rc;
}
static int scan_loop(struct r1_worker_control *c,struct scan_worker *w,
                     int (*pump)(void *),void *ctx){
    if(!c || !w || w->endpoint || __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)) return -1;
    struct scan_endpoint *e=scan_open(1);
    if(!e) return -1;
    w->endpoint=e;
    int rc;
    do{
        if(r1_scan_step(w)<0){rc=-1;break;}
        if(!pump) rc=pause_worker(c,80000);
        else if(__atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)) rc=0;
        else if(pump(ctx)<0) rc=-1;
        else rc=__atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)?0:1;
    }while(rc>0);
    __atomic_store_n(&e->heartbeat,0,__ATOMIC_RELEASE);
    __atomic_store_n(&e->state,SCAN_DEAD,__ATOMIC_RELEASE);
    if(shm_unlink(R1_SCAN_NODE)) rc=-1;
    if(munmap(e,sizeof(*e))) rc=-1;
    w->endpoint=NULL;
    return rc;
}
int r1_run_scan(struct r1_worker_control *c,struct scan_worker *w){
    return scan_loop(c,w,NULL,NULL);
}
int r1_run_camera(struct r1_worker_control *c,struct camera_worker *w){
    if(!c || !w || !w->acquire || !w->release || w->quarantined ||
       __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)) return -1;
    struct camera_channel *e=camera_publish();
    if(!e) return -1;
    int rc;
    do{
        camera_service_request(e,w);
        if(w->quarantined || camera_get(&e->state)==CAMERA_STOP){rc=-1;break;}
        rc=pause_worker(c,25000);
    }while(rc>0);
    /* The process that owns the device grant must retain it after a DMA
     * fault. The client mapping only contains a copied preview. */
    camera_stop_worker(e);
    if(shm_unlink(CAMERA_NODE)) rc=-1;
    if(munmap(e,sizeof(*e))) rc=-1;
    return rc;
}

#ifdef R1_NVDATA_READ
#ifdef __QNXNTO__
#include "radio/qwdi-control.h"
#include "radio/conn-io.h"
#include "../../../physical/radio-pmic.h"
int r1_run_mapped_wifi(struct r1_worker_control *c,struct soc1_board *b,struct soc1_memory *m,
                       const struct r1_bus *storage,const struct soc1_policy *policy,uint64_t end){
    if(!c || !b || !m || !storage || !soc1_policy_valid(policy) ||
       !b->dma.now || b->dma.now(b->dma.context)>=end ||
       __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE) || soc1_memory_open(m)) return -1;
    if(b->io && soc1_io_open(b->io,m->tree,m->bytes)) {
        soc1_memory_close(m);
        return -1;
    }
    if(soc1_memory_bind(m,b)) {
        if(b->io) soc1_io_close(b->io);
        soc1_memory_close(m);
        return -1;
    }
    /* Supply the power sequence but defer it until calibration and every
     * firmware digest have been checked. BTIF clocks remain BSP-owned. */
    if(!b->admit_wlan || !b->authorize_dma || !b->dma.owned ||
       !b->domain.read32 || !b->domain.write32 || !b->domain.delay_us ||
       b->power.state!=SOC1_COLD || b->dma.context!=b->domain.ctx ||
       __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)) return -1;
    b->power=(struct soc1_power){.domain=&b->domain,.now=b->dma.now,.rails=r1_radio_rails};
    b->cold_btif=m->btif;
    /* Never unmap on worker exit. A failed start can leave DMA running. */
    return r1_run_wifi(c,b,m->tree,m->bytes,storage,policy,end);
}
static int serve_control(void *ctx){return soc1_control_poll(ctx);}
#endif
int r1_radio_ready(const struct soc1_board *b){
    return b && __atomic_load_n(&b->bluetooth_allowed,__ATOMIC_ACQUIRE)==1;
}
static void choose_address(const struct soc1_board *b,uint8_t out[6]) {
    memcpy(out,b->bluetooth_address,6);
    if(soc1_bt_address_valid(out)) return;
    /* Same on every boot, unique to the unit, and marked as made up here. */
    memcpy(out,b->session.scanner.caps.mac,6);
    out[0]=(uint8_t)((out[0]&0xfc)|2);
}
int r1_run_bluetooth(struct r1_worker_control *c,struct soc1_board *b,const char *path) {
    if(!c || !path || !r1_radio_ready(b) || __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)) return -1;
    struct btif_port *port=b->conn.link.port;
    struct soc1_bt *bt=calloc(1,sizeof *bt);
    struct bt_socket *hub=calloc(1,sizeof *hub);
    uint8_t address[6];
    choose_address(b,address);
    int rc=-1;
    if(!bt || !hub || soc1_bt_open(bt,&b->conn,address,port->now(port->base)+6000000)) goto done;
    if(!bt_socket_open(hub,bt,path)) {
        for(rc=1;rc>0;) {
            rc=bt_socket_step(hub);
            if(rc<0) break;
            /* Yield only when idle. A busy link is drained without delay. */
            if(!rc) rc=pause_worker(c,1000);
            else rc=!__atomic_load_n(&c->stop,__ATOMIC_ACQUIRE);
        }
        bt_socket_close(hub);
    }
    /* Always detach: the conn outlives bt, and a late packet must not reach it. */
    if(bt && soc1_bt_close(bt,port->now(port->base)+2000000) && !b->conn.link.error) rc=-1;
done:
    free(hub);
    free(bt);
    return rc;
}
/* Run on the board owner's worker. The owner must hold its grant until
 * join, including after an uncertain failure. Never create the Settings
 * endpoint while firmware, DMA or calibration are still being prepared. */
int r1_run_wifi(struct r1_worker_control *control,struct soc1_board *b,
                const void *tree,size_t len,const struct r1_bus *storage,
                const struct soc1_policy *policy,uint64_t deadline) {
    if(!control || __atomic_load_n(&control->stop,__ATOMIC_ACQUIRE) ||
       soc1_board_load(b,tree,len,storage,policy,deadline)) return -1;
    if(__atomic_load_n(&control->stop,__ATOMIC_ACQUIRE)) return 0;
    __atomic_store_n(&b->bluetooth_allowed,1,__ATOMIC_RELEASE);
#ifdef __QNXNTO__
    /* Serialize Settings and supplicant requests on the same DMA owner. */
    struct soc1_control *driver=soc1_control_open(&b->session);
    if(!driver) return -1;
    int rc=scan_loop(control,&b->session.scanner,serve_control,driver);
    soc1_control_close(driver);
    return rc;
#else
    return r1_run_scan(control,&b->session.scanner);
#endif
}
#endif
