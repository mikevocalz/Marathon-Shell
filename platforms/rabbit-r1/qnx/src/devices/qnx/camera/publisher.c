#include "publisher.h"
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
struct camera_channel *camera_publish(void) {
    int fd=shm_open(CAMERA_NODE,O_CREAT|O_EXCL|O_RDWR,0600);
    if(fd<0)return NULL;
    struct camera_channel *p=MAP_FAILED;
    if(!ftruncate(fd,sizeof(*p)))
        p=mmap(NULL,sizeof(*p),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if(p==MAP_FAILED) {
        shm_unlink(CAMERA_NODE);
        return NULL;
    }
    memset(p,0,sizeof(*p));
    camera_put(&p->magic,CAMERA_MAGIC);
    return p;
}
int camera_retire(struct camera_channel *p) {
    if(!p || camera_get(&p->magic)!=CAMERA_MAGIC)return -1;
    if(!camera_claim(&p->state,CAMERA_IDLE,CAMERA_STOP))return -1;
    camera_put(&p->magic,0);
    memset(p->pixels,0,sizeof p->pixels);
    int removed=shm_unlink(CAMERA_NODE);
    int released=munmap(p,sizeof(*p));
    return removed || released ? -1 : 0;
}
