#include "channel.h"
#undef CAMERA_NODE
#define CAMERA_NODE "/marathon-publisher-test"
#include "publisher.c"
#include <assert.h>
int main(void) {
    struct camera_channel *p=camera_publish();
    assert(p && !camera_publish());
    assert(camera_get(&p->magic)==CAMERA_MAGIC);
    assert(camera_claim(&p->state,CAMERA_IDLE,CAMERA_REQUEST));
    assert(camera_retire(p)==-1);
    assert(camera_claim(&p->state,CAMERA_REQUEST,CAMERA_CAPTURE));
    assert(camera_retire(p)==-1);
    camera_put(&p->state,CAMERA_READY);
    assert(camera_retire(p)==-1);
    camera_put(&p->state,CAMERA_IDLE);
    assert(!camera_retire(p));
    p=camera_publish();
    assert(p && !camera_retire(p));
}
