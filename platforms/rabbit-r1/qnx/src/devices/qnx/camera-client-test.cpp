#ifndef R1_WORKER_TEST
#error Use only the isolated test channel
#endif
#include "camera-client.h"
#include "storage/roll.h"
#include <QTemporaryDir>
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
static void checkGallery(const QImage &frame) {
    QTemporaryDir dir;
    check(dir.isValid());
    MMKV::initializeMMKV(dir.path().toStdString(),MMKVLogError);
    int id;
    {
        Roll roll;
        check(roll.open(dir.path()));
        id=roll.add(frame);
        check(id>0 && roll.index().size()==1);
        check(roll.index().front().toMap()["album"]=="Camera");
    }
    {
        Roll roll;
        check(roll.open(dir.path()));
        QSize size;
        auto recovered=roll.requestImage(QString::number(id),&size,{});
        check(size==frame.size() && recovered==frame);
        check(roll.add(frame) && roll.add(frame) && roll.add(frame) && !roll.add(frame));
        check(roll.erase(id) && !roll.erase(id));
        check(roll.requestImage(QString::number(id),&size,{}).isNull());
        check(roll.add(frame)>id && roll.index().size()==4);
    }
    {
        Roll roll;
        check(roll.open(dir.path()) && roll.index().size()==4);
        check(roll.requestImage(QString::number(id),nullptr,{}).isNull());
    }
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
    // Packed 10-bit Gb/B/R/Gr cells. Exercise conversion, IPC and the
    // actual MMKV image provider without publishing a production endpoint.
    static uint8_t raw[R1_LINES][R1_PITCH];
    const uint8_t red[]={255,3,240,63,0};
    for(int row=1;row<R1_LINES;row+=2)
        for(int x=0;x<R1_PITCH;x+=5) memcpy(raw[row]+x,red,sizeof red);
    check(r1_preview(raw[0],sizeof raw,R1_PITCH,c->pixels,R1_HEIGHT*R1_WIDTH));
    camera_put(&c->state,CAMERA_READY);
    check(client.poll(image)==1 && image.width()==R1_WIDTH && image.height()==R1_HEIGHT);
    check(image.pixelColor(0,0)==QColor(Qt::red) && camera_get(&c->state)==CAMERA_IDLE);
    check(!c->pixels[0] && !c->pixels[R1_WIDTH*R1_HEIGHT-1]);
    checkGallery(image);
    CameraClient other;
    check(client.start(true));
    const auto generation=c->generation;
    check(!other.start(false) && !client.start(false) && c->front && c->generation==generation);
    check(camera_claim(&c->state,CAMERA_REQUEST,CAMERA_CAPTURE));
    c->pixels[37]=0x11223344;
    camera_put(&c->state,CAMERA_READY);
    client.closeChannel();
    check(camera_get(&c->state)==CAMERA_IDLE && !c->pixels[37]);
    check(client.start(false) && camera_claim(&c->state,CAMERA_REQUEST,CAMERA_CAPTURE));
    client.closeChannel();
    check(camera_get(&c->state)==CAMERA_ABANDONED);
    retire(c);
    std::puts("PASS HI846 RAW10 conversion, exclusive shutter, abandoned frame cleanup, MMKV Gallery reopen, full roll, delete and reuse");
    std::puts("PASS camera reconnect after idle and mid-capture stops, new frame and pending capture cancellation");
}
