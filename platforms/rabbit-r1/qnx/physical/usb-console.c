#include "usb-console.h"
#include "usb-restart.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

/* Only the System input loop owns this ring. No open file descriptors,
 * concurrent USB polling, host-selected paths, keystrokes or browser logs. */
static struct { uint32_t last; uint64_t ms; char lines[R1_CONSOLE_DEPTH][56]; } logbook;
static void le32(uint8_t *p,uint32_t n) {
    for(unsigned i=0;i<4;i++) p[i]=(uint8_t)(n>>(8*i));
}
void r1_console_log(const char *line) {
    if(!line || !*line) return;
    if(logbook.last==UINT32_MAX) logbook.last=0;
    char *dst=logbook.lines[logbook.last++%R1_CONSOLE_DEPTH];
    memset(dst,0,56);
    for(unsigned i=0;i<55 && line[i];i++)
        dst[i]=line[i]>=32 && line[i]<127?line[i]:'?';
}
void r1_console_frame(uint8_t f[64],uint32_t seq) {
    memset(f,0,64);
    le32(f,logbook.last);
    if(!seq) {
        le32(f+4,(uint32_t)(logbook.ms/1000));
        memcpy(f+8,R1_CONSOLE_ID,sizeof R1_CONSOLE_ID);
    } else if(seq<=logbook.last && logbook.last-seq<R1_CONSOLE_DEPTH) {
        le32(f+4,seq);
        memcpy(f+8,logbook.lines[(seq-1)%R1_CONSOLE_DEPTH],56);
    }
}
#ifndef R1_USB_MODEL
/* radio-report emits only hardware resource diagnostics. Never expose
 * general process stdout, which can contain user data. */
static void observe(void) {
    static unsigned complete,control;
    if(!complete) {
        char buf[512];
        int fd=open("/dev/shmem/r1-wifi-report",O_RDONLY|O_NONBLOCK|O_NOFOLLOW);
        if(fd>=0) {
            ssize_t n=read(fd,buf,sizeof buf-1);
            close(fd);
            if(n>0 && buf[n-1]=='\n') {
                buf[n]=0;
                char *save=NULL;
                for(char *s=strtok_r(buf,"\n",&save);s;s=strtok_r(NULL,"\n",&save))
                    r1_console_log(s);
                complete=1;
            }
        }
    }
    unsigned state=access("/dev/wlan0_ctrl",F_OK)==0?2:1;
    if(state!=control) {
        r1_console_log(state==2?"Wi-Fi control endpoint present":"Wi-Fi control endpoint absent");
        control=state;
    }
}
#endif
void r1_console_tick(uint64_t ms) {
    static uint64_t retry,next;
    static enum r1_link prior;
    logbook.ms=ms;
    if(ms>=next) {
        if(!next) r1_console_log("Marathon QNX System input loop running");
        next=ms+1000;
#ifndef R1_USB_MODEL
        observe();
#endif
    }
    if(ms<retry) return;
    enum r1_link link=r1_usb_poll(0);
    retry=ms+(link<LINK_WAIT?250:1);
    if(link!=prior) {
        static const char *const names[]={"off","clock gated","no peripheral VBUS",
            "controller busy","waiting for host","address assigned","configured"};
        if(link<=LINK_READY) {
            char line[56];
            snprintf(line,sizeof line,"USB %s",names[link]);
            r1_console_log(line);
        }
        prior=link;
    }
}
