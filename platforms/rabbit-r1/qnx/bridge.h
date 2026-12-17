#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
struct command {int kind,x,y;};
struct bridge {unsigned ready,writer,reader,guard,delayIndex,voltage,cable,power,showPower; struct command q[64]; uint32_t frame[640][480];};
#define READ(x) __atomic_load_n(&(x),__ATOMIC_ACQUIRE)
#define SEND(x,v) __atomic_store_n(&(x),v,__ATOMIC_RELEASE)
static struct bridge *connect_panel(int create){
 int fd=shm_open("/marathon-frame",O_RDWR|(create?O_CREAT:0),0600);
 if(fd<0)return NULL;
 if(create && ftruncate(fd,sizeof(struct bridge))){close(fd);return NULL;}
 struct bridge *b=(struct bridge*)mmap(NULL,sizeof(struct bridge),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
 close(fd);return (void*)b==MAP_FAILED?NULL:b;
}
