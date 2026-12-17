#pragma once
#include "scan.h"
#include "capability.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>

#ifdef R1_NETWORK_CLIENT_TEST
#define R1_SCAN_NODE "/marathon-test-nets"
#else
#define R1_SCAN_NODE "/marathon-networks-v1"
#endif
enum scan_state { SCAN_IDLE, SCAN_REQUEST, SCAN_BUSY, SCAN_RESULTS, SCAN_ERROR, SCAN_CANCEL, SCAN_DEAD };
struct scan_endpoint {
    uint32_t magic,state;
    uint64_t heartbeat;
    struct soc1_networks result;
};
static inline uint64_t scan_time(void){
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)) return 0;
    return (uint64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static inline struct scan_endpoint *scan_open(int create){
    int fd=shm_open(R1_SCAN_NODE,O_RDWR|(create?O_CREAT|O_EXCL:0),0600);
    if(fd<0) return NULL;
    struct stat st;
    size_t size=sizeof(struct scan_endpoint);
#ifdef __APPLE__
    size=(size+getpagesize()-1)/getpagesize()*getpagesize();
#endif
    void *p=MAP_FAILED;
    if((!create || !ftruncate(fd,sizeof(struct scan_endpoint))) &&
       !fstat(fd,&st) && st.st_size==(off_t)size && st.st_uid==geteuid() && !(st.st_mode&0077))
        p=mmap(NULL,sizeof(struct scan_endpoint),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if(p==MAP_FAILED){if(create) shm_unlink(R1_SCAN_NODE); return NULL;}
    struct scan_endpoint *e=(struct scan_endpoint *)p;
    if(create) __atomic_store_n(&e->magic,0x4d534331u,__ATOMIC_RELEASE);
    if(__atomic_load_n(&e->magic,__ATOMIC_ACQUIRE)!=0x4d534331u){
        munmap(p,sizeof(*e));return NULL;
    }
    return e;
}
static inline int scan_claim(struct scan_endpoint *e,uint32_t before,uint32_t after){
    return __atomic_compare_exchange_n(&e->state,&before,after,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
}
static inline unsigned scan_state_of(const struct scan_endpoint *e){
    return __atomic_load_n(&e->state,__ATOMIC_ACQUIRE);
}
static inline int scan_fresh(const struct scan_endpoint *e,uint64_t now){
    if(!e) return 0;
    uint64_t t=__atomic_load_n(&e->heartbeat,__ATOMIC_ACQUIRE);
    unsigned state=scan_state_of(e);
    return state<SCAN_DEAD && t && now>=t && now-t<(state==SCAN_BUSY?7500u:1500u);
}
static inline void scan_abandon(struct scan_endpoint *e){
    if(!e) return;
    if(scan_claim(e,SCAN_REQUEST,SCAN_IDLE) || scan_claim(e,SCAN_BUSY,SCAN_CANCEL)) return;
    if(scan_state_of(e)==SCAN_RESULTS || scan_state_of(e)==SCAN_ERROR){
        __builtin_memset(&e->result,0,sizeof e->result);
        __atomic_store_n(&e->state,SCAN_IDLE,__ATOMIC_RELEASE);
    }
}
struct scan_worker {
    struct soc1_startup *radio;
    struct scan_endpoint *endpoint;
    struct soc1_channels region;
    struct soc1_caps caps;
    int (*wait_us)(void *,unsigned);
    uint8_t token;
    uint64_t next_scan;
};
int r1_scan_step(struct scan_worker *);
