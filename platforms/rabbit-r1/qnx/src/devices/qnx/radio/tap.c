#include "tap.h"
#include <net/if_tap.h>
#include <sys/ioctl.h>
#include <sys/sockio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

static int authorized(const struct soc1_station *s) {
    return s && (s->port==SOC1_OPEN || s->port==SOC1_CCMP) &&
           !(s->local[0]&1) && memcmp(s->local,(uint8_t[6]){0},6);
}
/* QNX retains a renamed TAP after its descriptor closes. Only destroy
 * the interface if its original index still owns the expected name. */
static int release_clone(int fd,int ctl,const char *name,unsigned index) {
    int rc=close(fd);
    if(ctl<0) return -1;
    if(index && name) {
        unsigned current=if_nametoindex(name);
        if(current==index) {
            struct ifreq req={0};
            memcpy(req.ifr_name,name,strlen(name)+1);
            if(ioctl(ctl,SIOCIFDESTROY,&req)<0 && errno!=ENXIO && errno!=ENODEV)
                rc=-1;
        } else if(current) rc=-1;
    }
    close(ctl);
    return rc;
}
int soc1_tap_close(struct soc1_tap *t) {
    if(!t || !t->name[0] || t->fd<0 || t->control<0) return -1;
    int rc=release_clone(t->fd,t->control,t->name,t->index);
    *t=(struct soc1_tap){.fd=-1,.control=-1};
    return rc;
}
int soc1_tap_prepare(struct soc1_tap *t,const uint8_t local[6]) {
    if(!t || t->name[0] || !local || (local[0]&1) || !memcmp(local,(uint8_t[6]){0},6)) return -1;
    struct ifreq req={0};
    int fd=open("/dev/tap",O_RDWR|O_NONBLOCK|O_CLOEXEC);
    if(fd<0) return -1;
    unsigned index=0;
    int ctl=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if(ctl<0 || ioctl(fd,TAPGIFNAME,&req)<0) goto fail;
    if(strncmp(req.ifr_name,"tap",3) || !req.ifr_name[3] ||
       !memchr(req.ifr_name,0,sizeof req.ifr_name) ||
       strspn(req.ifr_name+3,"0123456789")!=strlen(req.ifr_name+3)) {
        errno=EINVAL;goto fail;
    }
    /* Keep Marathon's DHCP and link sampling restricted to wlan0. Rename
     * only our just-cloned descriptor. Never adopt an existing interface. */
    index=if_nametoindex(req.ifr_name);
    if(!index) goto fail;
    char name[]="wlan0";
    req.ifr_data=name;
    if(ioctl(ctl,SIOCSIFNAME,&req)<0) goto fail;
    memset(&req,0,sizeof req);
    memcpy(req.ifr_name,name,sizeof name);
    if(if_nametoindex(name)!=index) {errno=ENXIO;goto fail;}
    req.ifr_addr.sa_family=AF_LINK;
    req.ifr_addr.sa_len=6;
    memcpy(req.ifr_addr.sa_data,local,6);
    if(ioctl(ctl,SIOCSIFLLADDR,&req)<0 || ioctl(ctl,SIOCGIFFLAGS,&req)<0) goto fail;
    req.ifr_flags|=IFF_UP;
    if(ioctl(ctl,SIOCSIFFLAGS,&req)<0) goto fail;
    *t=(struct soc1_tap){.fd=fd,.control=ctl,.index=index};
    memcpy(t->name,req.ifr_name,sizeof t->name);
    memcpy(t->local,local,6);
    return 0;
fail: {
    int error=errno;
    release_clone(fd,ctl,req.ifr_name,index);
    errno=error;
    return -1;
}
}
int soc1_tap_open(struct soc1_tap *t,const struct soc1_station *s) {
    return authorized(s)?soc1_tap_prepare(t,s->local):-1;
}
static int transient(void) {
    return errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK;
}
int soc1_tap_step(struct soc1_tap *t,struct soc1_axi *a,const struct soc1_station *s,
                  int (*eapol)(void *,const uint8_t *,size_t),void *ctx) {
    if(!t || !t->name[0] || t->fd<0 || !a || !a->data || !authorized(s) ||
       memcmp(t->local,s->local,6) || t->length>1514) return -1;
    uint8_t frame[1514];
    size_t n;
    int rc=soc1_rx_frame(a,s,frame,sizeof frame,&n);
    if(rc<0) return -1;
    if(rc==SOC1_RX_EAPOL && (!eapol || eapol(ctx,frame,n))) return -1;
    if(rc==SOC1_RX_ETHERNET) {
        ssize_t written=write(t->fd,frame,n);
        if(written!=(ssize_t)n && !(written<0 && transient())) return -1;
    }
    if(!t->length) {
        ssize_t count=read(t->fd,t->queued,sizeof t->queued);
        if(count<0 && transient()) return rc!=SOC1_RX_EMPTY;
        if(count<=0) return -1;
        /* Supplicant traffic never originates on the IP interface. */
        if(count<14 || count>1514 || memcmp(t->queued+6,s->local,6) ||
           (t->queued[12]==0x88 && t->queued[13]==0x8e) ||
           t->queued[12]<6 || (t->queued[12]==0x81 && !t->queued[13]) ||
           (t->queued[12]==0x88 && t->queued[13]==0xa8)) return 1;
        t->length=(size_t)count;
    }
    int sent=soc1_tx_frame(a,s,t->queued,t->length);
    if(sent<0) return -1;
    if(sent) t->length=0;
    return sent || rc!=SOC1_RX_EMPTY;
}
