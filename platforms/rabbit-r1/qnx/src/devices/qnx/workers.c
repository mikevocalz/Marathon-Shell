#include "workers.h"
#include <errno.h>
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
    int rc=r1_audio_bind(b,tree,n,e);
    if(!rc){
        for(;;){
            if(r1_audio_step(&b->output)){rc=-1;break;}
            int next=pause_worker(c,b->output.kind?5000:50000);
            if(next<=0){rc=next;break;}
        }
        if(r1_audio_end(&b->output)) rc=-1;
        b->output.endpoint=NULL;
    }
    if(shm_unlink(R1_SOUND_NODE)) rc=-1;
    if(munmap(e,sizeof(*e))) rc=-1;
    return rc;
}
int r1_run_scan(struct r1_worker_control *c,struct scan_worker *w){
    if(!c || !w || w->endpoint || __atomic_load_n(&c->stop,__ATOMIC_ACQUIRE)) return -1;
    struct scan_endpoint *e=scan_open(1);
    if(!e) return -1;
    w->endpoint=e;
    int rc;
    do{
        if(r1_scan_step(w)<0){rc=-1;break;}
        rc=pause_worker(c,80000);
    }while(rc>0);
    __atomic_store_n(&e->heartbeat,0,__ATOMIC_RELEASE);
    __atomic_store_n(&e->state,SCAN_DEAD,__ATOMIC_RELEASE);
    if(shm_unlink(R1_SCAN_NODE)) rc=-1;
    if(munmap(e,sizeof(*e))) rc=-1;
    w->endpoint=NULL;
    return rc;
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
    camera_put(&e->state,CAMERA_STOP);
    camera_put(&e->magic,0);
    if(shm_unlink(CAMERA_NODE)) rc=-1;
    if(munmap(e,sizeof(*e))) rc=-1;
    return rc;
}

#ifdef R1_NVDATA_READ
/* Run on the board owner's worker. The owner must hold its grant until
 * join, including after an uncertain failure. Never create the Settings
 * endpoint while firmware, DMA or calibration are still being prepared. */
int r1_run_wifi(struct r1_worker_control *control,struct soc1_board *b,
                const void *tree,size_t len,const struct r1_bus *storage,
                const struct soc1_policy *policy,uint64_t deadline) {
    if(!control || __atomic_load_n(&control->stop,__ATOMIC_ACQUIRE) ||
       soc1_board_load(b,tree,len,storage,policy,deadline)) return -1;
    if(__atomic_load_n(&control->stop,__ATOMIC_ACQUIRE)) return 0;
    return r1_run_scan(control,&b->session.scanner);
}
#endif
