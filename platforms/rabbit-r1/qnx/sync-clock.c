#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <net/if.h>
#include <ifaddrs.h>
#include <unistd.h>
#include <spawn.h>
#include <process.h>
#include <time.h>
#include <fcntl.h>
#include <string.h>
#include <sys/wait.h>
#include <signal.h>
#include "src/devices/qnx/link-state.h"

static struct link_status sample(void) {
    struct ifaddrs *list=NULL;
    struct link_status s={0};
    if(getifaddrs(&list)) return s;
    s.wifi=WLAN_MISSING;
    for(struct ifaddrs *it=list;it;it=it->ifa_next) {
        unsigned ip=0, flags=it->ifa_flags;
        if(it->ifa_addr && it->ifa_addr->sa_family==AF_INET)
            ip=ntohl(((struct sockaddr_in*)it->ifa_addr)->sin_addr.s_addr);
        link_sample(&s,it->ifa_name && !strcmp(it->ifa_name,"wlan0"),
                    flags&IFF_UP,flags&IFF_RUNNING,flags&IFF_LOOPBACK,ip);
    }
    freeifaddrs(list);
    return s;
}
static void publish(unsigned state,uint64_t sec) {
    /* Sequence-free snapshot. The reader rejects short or expired samples. */
    uint64_t snapshot=sec*8+state;
    int fd=open("/dev/shmem/marathon-link",O_WRONLY|O_CREAT|O_TRUNC,0600);
    if(fd>=0) {
        (void)write(fd,&snapshot,sizeof snapshot);
        close(fd);
    }
}
#ifdef R1_SERVICE_POLICY_ID
#include "service-policy.h"
#endif

int main(void) {
#ifdef R1_SERVICE_POLICY_ID
    if (!r1_enter_service_policy("marathon_clock_t"))
        return 77;
#endif
    struct clock_policy p={0};
    pid_t child=-1;
    uint64_t expires=0;
    for(;;sleep(2)) {
        struct timespec t;
        if(clock_gettime(CLOCK_MONOTONIC,&t)) continue;
        uint64_t now=(uint64_t)t.tv_sec;
        struct link_status s=sample();
        publish(s.wifi,now);
        if(child>0) {
            int status=0;
            pid_t r=waitpid(child,&status,WNOHANG);
            if(!r) {
                if(now>=expires) kill(child,SIGKILL);
                continue;
            }
            if(r<0 && errno==EINTR) continue;
            child=-1;
            if(r>0 && WIFEXITED(status) && !WEXITSTATUS(status) && time(NULL)>=1767225600) {
                int fd=open("/dev/shmem/network-time",O_WRONLY|O_CREAT,0600);
                if(fd>=0) close(fd);
                p.next=now+3600;
            } else p.next=now+90;
        }
        if(!sync_due(&p,s.usable,now)) continue;
        child=spawnl(P_NOWAIT,"/proc/boot/ntpdate","ntpdate","-b","-u","-t","2",
                     "216.239.35.0","216.239.35.4","216.239.35.8",(char*)NULL);
        expires=now+30;
        if(child<0) p.next=now+90;
    }
}
