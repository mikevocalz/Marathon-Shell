#if !defined(R1_WORKER_TEST) || !defined(R1_NETWORK_CLIENT_TEST) || !defined(R1_CAM_BUS_MODEL) || !defined(R1_SIDEKEY_TEST)
#error Worker tests require isolated endpoints and register models
#endif
#include "workers.h"
#include "audio/amp-fixture.h"
#include "../../../physical/pmic-fixture.h"
#include "radio/scan-fixture.h"
#include <pthread.h>
#include <errno.h>
static struct r1_worker_control ctl[3];
static struct camera_worker cam;
static struct r1_audio_board audio;
static struct scan_worker wireless;
static _Alignas(4096) uint32_t afe_bank[1024],top[1024],infra[1024],gpio[1024];
static _Alignas(4096) int16_t sram[4096];
static unsigned claimed,released;
static int take(void *ctx,struct r1_camera_board *b){
    assert(ctx==&cam && !b->used);
    claimed++;
    return 0;
}
static int give(void *ctx,struct r1_camera_board *b){
    assert(ctx==&cam && b->used);
    released++;
    return 0;
}
enum r1_cam_result r1_board_capture(struct r1_camera_board *b,uint32_t *out,size_t count){
    assert(count==R1_WIDTH*R1_HEIGHT && b->facing==180);
    b->used=1;out[0]=0x12345678;
    return R1_CAM_OK;
}
static size_t tree_size;
static void *run(void *ctx){
    uintptr_t index=(uintptr_t)ctx;
    int rc=index==0?r1_run_camera(&ctl[0],&cam):index==1?r1_run_scan(&ctl[1],&wireless):
        r1_run_audio(&ctl[2],&audio,tree,tree_size);
    return (void *)(intptr_t)rc;
}
static void wait_tick(void){
    struct timespec t={.tv_nsec=1000000};
    nanosleep(&t,NULL);
}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    tree_size=fread(tree,1,sizeof tree,f);fclose(f);
    cam=(struct camera_worker){.ctx=&cam,.acquire=take,.release=give};
    struct soc1_axi a={.pool=pool,.bytes=sizeof pool,.physical=0xbe000000,
        .pdma=regs,.register_bytes=4096,.context=regs,.now=step,.owned=owns};
    struct soc1_hif h;
    struct soc1_startup s={.bus=&a,.hif=&h,.attempted=1,.ready=1};
    assert(!soc1_axi_prepare(&a,&h) && !soc1_axi_bind(&a));
    regs[0x208/4]=5;stream=1;
    wireless=(struct scan_worker){.radio=&s,.region={3,0,{1,6,11}},.wait_us=wait_for_dma};
    audio=(struct r1_audio_board){.ctx=&st,.exclusive=ready,
        .amp_bus={{page,0x11007000,4096,&st,ready,tick,0},amp_pause,disable,ready},
        .afe=afe_bank,.top=top,.infra=infra,.gpio=gpio,.sram=sram};
    reg[10]=0x5710;reg[0x208c]=0x66;reg[0x221e]=0x10;
    top[0x80/4]=1;gpio[0x410/4]=0x11011101;
    afe_bank[0x44/4]=0x11221000;
    st.now=3000000;
    pthread_t threads[3];
    for(uintptr_t i=0;i<3;i++) assert(!pthread_create(threads+i,NULL,run,(void*)i));
    int fd=-1;
    struct scan_endpoint *net=NULL;
    struct audio_endpoint *speaker=NULL;
    for(int i=0;i<1500;i++){
        if(fd<0) fd=shm_open(CAMERA_NODE,O_RDWR,0);
        if(!net) net=scan_open(0);
        if(!speaker) speaker=audio_open(0);
        if(fd>=0 && scan_fresh(net,scan_time()) && audio_status(speaker,3000)==R1_READY) break;
        wait_tick();
    }
    assert(fd>=0 && speaker && net);
    struct camera_channel *im=mmap(NULL,sizeof(*im),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    assert(im!=MAP_FAILED && camera_get(&im->magic)==CAMERA_MAGIC);
    assert(camera_claim(&im->state,CAMERA_IDLE,CAMERA_REQUEST));
    assert(scan_claim(net,SCAN_IDLE,SCAN_REQUEST));
    assert(audio_send(speaker,R1_PREVIEW,30,3000));
    for(unsigned i=0;i<1000 && audio_status(speaker,3010)!=R1_PLAYING;i++) wait_tick();
    assert(audio_status(speaker,3010)==R1_PLAYING);
    assert(audio_send(speaker,R1_QUIET,0,3010));
    for(int i=0;i<1200 && (scan_state_of(net)!=SCAN_RESULTS || camera_get(&im->state)!=CAMERA_READY ||
        audio_status(speaker,3020)!=R1_READY);i++) wait_tick();
    assert(scan_state_of(net)==SCAN_RESULTS && net->result.count==3);
    assert(camera_get(&im->state)==CAMERA_READY && im->pixels[0]==0x12345678);
    assert(audio_status(speaker,3020)==R1_READY);
    struct pcm_channel *app=pcm_open(0);
    int16_t tone[256]={1000};
    assert(app && pcm_write(app,tone,256)==256 && audio_send(speaker,R1_STREAM,40,3020));
    for(unsigned i=0;i<1000 && audio_status(speaker,3030)!=R1_PLAYING;i++) wait_tick();
    assert(audio_status(speaker,3030)==R1_PLAYING);
    assert(audio_send(speaker,R1_QUIET,0,3030));
    for(unsigned i=0;i<1000 && audio_status(speaker,3040)!=R1_READY;i++) wait_tick();
    assert(audio_status(speaker,3040)==R1_READY);
    scan_abandon(net);camera_abandon(im);
    for(int i=0;i<3;i++) r1_worker_stop(ctl+i);
    for(int i=0;i<3;i++){
        void *rc;
        assert(!pthread_join(threads[i],&rc) && !rc);
    }
    assert(claimed==1 && released==1 && !audio.retired && !afe_bank[4]);
    assert(!scan_fresh(net,scan_time()) && !audio_status(speaker,3020) && !camera_get(&im->magic));
    assert(!scan_open(0) && !audio_open(0) && !pcm_open(0) && shm_open(CAMERA_NODE,O_RDWR,0)<0 && errno==ENOENT);
    munmap(app,sizeof(*app));munmap(speaker,sizeof(*speaker));munmap(net,sizeof(*net));munmap(im,sizeof(*im));
    puts("PASS concurrent camera, scan and audio worker requests, lease release and endpoint retirement");
    return 0;
}
