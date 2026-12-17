#pragma once
#include <QImage>
#include "camera/channel.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <QElapsedTimer>
class CameraClient {
    camera_channel *channel = nullptr;
    QElapsedTimer deadline;
    uint32_t generation = 0;
    // A cold start adds motor homing and two seconds of settling to
    // the sensor, DMA and parking deadline.
    static constexpr qint64 captureLimitMs=7500;
public:
    CameraClient() = default;
    CameraClient(const CameraClient &) = delete;
    CameraClient &operator=(const CameraClient &) = delete;
    ~CameraClient() { closeChannel(); }
    void closeChannel() {
        if (!channel) return;
        if (deadline.isValid() && camera_get(&channel->generation)==generation) camera_abandon(channel);
        deadline.invalidate();
        munmap(channel,sizeof(*channel));
        channel=nullptr;
    }
    bool connectCamera() {
        if (channel) {
            if (camera_get(&channel->magic)==CAMERA_MAGIC &&
                camera_get(&channel->state)!=CAMERA_STOP) return true;
            closeChannel();
        }
        const int fd=shm_open(CAMERA_NODE,O_RDWR,0);
        if (fd<0) return false;
        struct stat st{};
        void *p=MAP_FAILED;
        size_t expected=sizeof(camera_channel);
#ifdef __APPLE__
        // Darwin reports the backing allocation rounded to a VM page.
        const size_t page=getpagesize();
        expected=((expected+page-1)/page)*page;
#endif
        if (!fstat(fd,&st) && st.st_size==static_cast<off_t>(expected) &&
            st.st_uid==geteuid() && !(st.st_mode & 0077))
            p=mmap(nullptr,sizeof(camera_channel),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        close(fd);
        if (p==MAP_FAILED) return false;
        channel=static_cast<camera_channel *>(p);
        if (camera_get(&channel->magic)!=CAMERA_MAGIC || camera_get(&channel->state)==CAMERA_STOP) {
            closeChannel();
            return false;
        }
        return true;
    }
    bool start(bool front) {
        if (deadline.isValid() || !connectCamera() ||
            !camera_claim(&channel->state,CAMERA_IDLE,CAMERA_RESERVING)) return false;
        generation=camera_get(&channel->generation)+1;
        camera_put(&channel->generation,generation);
        channel->front=front?1u:0u;
        if (!camera_claim(&channel->state,CAMERA_RESERVING,CAMERA_REQUEST)) return false;
        deadline.start();
        return true;
    }
    // 0 pending, 1 complete, -1 failed. Never release a live DMA buffer.
    int poll(QImage &image) {
        image=QImage();
        if (!channel || !deadline.isValid()) return -1;
        const auto state=camera_get(&channel->state);
        if (state==CAMERA_STOP || camera_get(&channel->magic)!=CAMERA_MAGIC ||
            camera_get(&channel->generation)!=generation) {
            closeChannel();
            return -1;
        }
        if (state==CAMERA_REQUEST || state==CAMERA_CAPTURE) {
            if (deadline.elapsed()<captureLimitMs) return 0;
            camera_abandon(channel);
            deadline.invalidate();
            return -1;
        }
        if ((state!=CAMERA_READY && state!=CAMERA_FAILED) ||
            !camera_claim(&channel->state,state,CAMERA_READING)) {
            deadline.invalidate();
            return -1;
        }
        if (state==CAMERA_READY && !channel->result && deadline.elapsed()<captureLimitMs)
            image=QImage(reinterpret_cast<const uchar *>(channel->pixels),R1_WIDTH,R1_HEIGHT,
                         R1_WIDTH*4,QImage::Format_RGBA8888).copy();
        // A concurrent worker shutdown is terminal. Never change STOP back to IDLE.
        if (!camera_release_frame(channel)) image=QImage();
        deadline.invalidate();
        return image.isNull() ? -1 : 1;
    }
};
