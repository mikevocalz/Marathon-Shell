#include "usb-link.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Linked into the System client instead of the MMIO transport. */
static struct r1_usb_link *link_page;
static unsigned generation;
void r1_usb_close(void) {
    if(link_page) atomic_store(&link_page->permit,0);
    generation=0;
}
enum r1_link r1_usb_poll(int allow_restart) {
    if(!link_page) {
        int fd=shm_open(R1_LINK_PATH,O_RDWR,0);
        if(fd<0) return LINK_BUSY;
        struct stat st;
        void *p=MAP_FAILED;
        if(!fstat(fd,&st) && st.st_size==sizeof *link_page)
            p=mmap(NULL,sizeof *link_page,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        close(fd);
        if(p==MAP_FAILED) return LINK_BUSY;
        link_page=p;
    }
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)) {r1_usb_close();return LINK_BUSY;}
    uint64_t ms=(uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
    if(!allow_restart) r1_usb_close();
    else {
        if(!generation || r1_usb_generation(atomic_load(&link_page->permit),ms)!=generation) {
            unsigned previous=atomic_load(&link_page->request);
            generation=1+(unsigned)(ms%65535);
            if(generation==previous) generation=generation%65535+1;
        }
        atomic_store(&link_page->permit,(ms<<16)|generation);
    }
    return r1_link_read(link_page,ms,generation);
}
