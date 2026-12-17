#include "usb-console.h"
#include "usb-link.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
int main(void) {
    int fd=shm_open(R1_LINK_PATH,O_CREAT|O_EXCL|O_RDWR,0600);
    if(fd<0 || ftruncate(fd,sizeof(struct r1_usb_link))) return 1;
    struct r1_usb_link *l=mmap(NULL,sizeof *l,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if(l==MAP_FAILED) return 1;
    /* Never block startup or the input loop on controller discovery. */
    while(access("/dev/shmem/marathon-display-ready",F_OK)) usleep(250000);
    sleep(8);
    unsigned active=0;
    for(;;) {
        struct timespec t;
        if(clock_gettime(CLOCK_MONOTONIC,&t)) return 1;
        uint64_t ms=(uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
        unsigned grant=r1_usb_generation(atomic_load(&l->permit),ms);
        if(active!=grant) {
            r1_usb_disarm();
            atomic_store(&l->request,0);
            active=grant;
        }
        enum r1_link state=r1_console_tick(ms,grant!=0);
        if(state==LINK_REQUEST && grant) atomic_store(&l->request,grant);
        else atomic_store(&l->state,state);
        atomic_store(&l->seen,ms);
        usleep(state<LINK_WAIT?100000:2000);
    }
}
