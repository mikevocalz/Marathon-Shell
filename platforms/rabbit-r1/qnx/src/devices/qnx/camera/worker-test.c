#include "publisher.h"
#include <assert.h>
#include <stdio.h>
static struct camera_channel c;
static int acquired, released, captured, fault;
static int acquire(void *ctx,struct r1_camera_board *b) {
    assert(ctx==&c && !b->used && !b->quarantined);
    ++acquired;
    if(fault==1) camera_abandon(&c);
    return fault==2?1:0;
}
static int release(void *ctx,struct r1_camera_board *b) {
    assert(ctx==&c && !b->quarantined && camera_get(&c.state)!=CAMERA_READY);
    ++released;
    return fault==4;
}
enum r1_cam_result r1_board_capture(struct r1_camera_board *b,uint32_t *pixels,size_t n) {
    assert(!b->used && n==R1_WIDTH*R1_HEIGHT);
    b->used=1;
    assert(b->facing==(c.front?0:180));
    pixels[0]=++captured;
    if(fault==3) { b->quarantined=1; return R1_CAM_QUARANTINED; }
    return R1_CAM_OK;
}
int main(void) {
    struct camera_worker w={.ctx=&c,.acquire=acquire,.release=release};
    camera_put(&c.magic,CAMERA_MAGIC);
    c.front=2;camera_put(&c.state,CAMERA_REQUEST);
    assert(camera_service_request(&c,&w) && c.state==CAMERA_FAILED && !acquired);
    for(unsigned i=1;i<=100;i++) {
        c.front=i%2;
        camera_put(&c.state,CAMERA_REQUEST);
        assert(camera_service_request(&c,&w) && c.state==CAMERA_READY && c.pixels[0]==i);
        assert(!camera_service_request(&c,&w));
    }
    fault=1; camera_put(&c.state,CAMERA_REQUEST);
    assert(camera_service_request(&c,&w) && c.state==CAMERA_IDLE && !c.pixels[0]);
    fault=2; camera_put(&c.state,CAMERA_REQUEST);
    assert(camera_service_request(&c,&w) && c.state==CAMERA_FAILED);
    assert(acquired==102 && released==101 && captured==100);
    for(fault=3;fault<=4;fault++) {
        struct camera_worker other={.ctx=&c,.acquire=acquire,.release=release};
        camera_put(&c.state,CAMERA_REQUEST);
        assert(camera_service_request(&c,&other) && c.state==CAMERA_STOP && other.quarantined);
        assert(!camera_service_request(&c,&other) && !c.pixels[0]);
    }
    assert(released==102);
    c.pixels[0]=55;
    camera_put(&c.state,CAMERA_READY);
    camera_stop_worker(&c);
    assert(!c.magic && c.state==CAMERA_STOP && !c.pixels[0]);
    camera_put(&c.magic,CAMERA_MAGIC);
    c.pixels[0]=77;
    camera_put(&c.state,CAMERA_READING);
    camera_stop_worker(&c);
    assert(!c.magic && c.state==CAMERA_STOP && c.pixels[0]==77);
    assert(!camera_release_frame(&c) && c.state==CAMERA_STOP && !c.pixels[0]);
    puts("PASS camera stop clears pending pixels and leaves an active reader exclusive ownership");
    puts("PASS 100 fresh captures, cancelled acquire, busy, capture and teardown quarantine");
}
