#include "channel.h"
#include "board.h"
#include <assert.h>
#include <string.h>
int capture_request(struct camera_channel *,struct r1_camera_board *);
static struct camera_channel buffer;
static int calls,abort_request;
static enum r1_cam_result status;
enum r1_cam_result r1_board_capture(struct r1_camera_board *b,uint32_t *pixels,size_t n) {
    assert(b && n==R1_WIDTH*R1_HEIGHT);
    assert(camera_get(&buffer.state)==CAMERA_CAPTURE);
    assert(!capture_request(&buffer,b));
    memset(pixels,0xab,n*sizeof(*pixels));
    if (abort_request) {
        camera_abandon(&buffer);
        assert(camera_get(&buffer.state)==CAMERA_ABANDONED);
        assert(!capture_request(&buffer,b));
    }
    ++calls;
    return status;
}
int main(void) {
    struct r1_camera_board b={0};
    assert(!capture_request(&buffer,&b));
    camera_put(&buffer.magic,CAMERA_MAGIC);
    for (int i=R1_CAM_OK;i<=R1_CAM_QUARANTINED;++i) {
        status=(enum r1_cam_result)i;
        camera_put(&buffer.state,CAMERA_REQUEST);
        assert(capture_request(&buffer,&b));
        assert(!capture_request(&buffer,&b));
        assert((int)buffer.result==i && calls==i+1);
        unsigned expected=i==R1_CAM_OK?CAMERA_READY:i==R1_CAM_QUARANTINED?CAMERA_STOP:CAMERA_FAILED;
        assert(camera_get(&buffer.state)==expected);
        for(unsigned j=0;j<R1_WIDTH*R1_HEIGHT;++j)
            assert(buffer.pixels[j]==(i?0:0xabababab));
    }
    abort_request=1;
    for(int i=R1_CAM_OK;i<=R1_CAM_QUARANTINED;i++) {
        status=(enum r1_cam_result)i;
        camera_put(&buffer.state,CAMERA_REQUEST);
        assert(capture_request(&buffer,&b));
        assert(camera_get(&buffer.state)==(i==R1_CAM_QUARANTINED?CAMERA_STOP:CAMERA_IDLE));
        for(unsigned j=0;j<R1_WIDTH*R1_HEIGHT;j++) assert(!buffer.pixels[j]);
    }
    camera_abandon(&buffer);
    assert(camera_get(&buffer.state)==CAMERA_STOP);
    for(unsigned st=CAMERA_REQUEST;st<=CAMERA_FAILED;st++) {
        if(st==CAMERA_CAPTURE) continue;
        camera_put(&buffer.state,st);
        camera_abandon(&buffer);
        assert(camera_get(&buffer.state)==CAMERA_IDLE);
    }
}
