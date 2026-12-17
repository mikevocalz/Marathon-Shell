#ifndef R1_WORKER_TEST
#error Use only the isolated test channel
#endif
#include "camera-client.h"
#include <cstdio>
#include <cstdlib>
static void check(bool ok) {
    if (!ok) { std::fprintf(stderr,"camera lifecycle regression\n"); std::exit(1); }
}
static camera_channel *createWorker() {
    const int fd=shm_open(CAMERA_NODE,O_RDWR | O_CREAT | O_EXCL,0600);
    check(fd>=0);
    check(!ftruncate(fd,sizeof(camera_channel)));
    void *p=mmap(nullptr,sizeof(camera_channel),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    check(p!=MAP_FAILED);
    auto *c=static_cast<camera_channel *>(p);
    camera_put(&c->magic,CAMERA_MAGIC);
    return c;
}
static void retire(camera_channel *c) {
    camera_put(&c->state,CAMERA_STOP);
    camera_put(&c->magic,0);
    check(!shm_unlink(CAMERA_NODE));
    check(!munmap(c,sizeof(*c)));
}
int main() {
    CameraClient client;
    QImage image;
    auto *c=createWorker();
    check(client.connectCamera());
    retire(c);
    check(!client.connectCamera());
    c=createWorker();
    check(client.start(true) && c->front && !client.poll(image));
    check(camera_claim(&c->state,CAMERA_REQUEST,CAMERA_CAPTURE));
    retire(c);
    check(client.poll(image)<0 && image.isNull());
    c=createWorker();
    check(client.start(false) && !c->front);
    check(camera_claim(&c->state,CAMERA_REQUEST,CAMERA_CAPTURE));
    c->pixels[0]=0xff0000ff;
    camera_put(&c->state,CAMERA_READY);
    check(client.poll(image)==1 && image.width()==R1_WIDTH && image.height()==R1_HEIGHT);
    check(image.pixelColor(0,0)==QColor(Qt::red) && camera_get(&c->state)==CAMERA_IDLE);
    check(client.start(false) && camera_claim(&c->state,CAMERA_REQUEST,CAMERA_CAPTURE));
    client.closeChannel();
    check(camera_get(&c->state)==CAMERA_ABANDONED);
    retire(c);
    std::puts("PASS camera reconnect after idle and mid-capture stops, new frame and pending capture cancellation");
}
