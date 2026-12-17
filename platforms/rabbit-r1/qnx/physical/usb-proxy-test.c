#include "usb-link.h"
#include <process.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
int main(void){
 if(r1_usb_poll(0)!=LINK_BUSY)return 1;
 puts("USB absent PASS");fflush(stdout);
 pid_t p=spawnl(P_NOWAIT,"/proc/boot/service-model","service-model",(char*)0);
 if(p<=0){perror("spawn");return 2;}
 int i=0;
 while(i++<200 && r1_usb_poll(0)!=LINK_CLOCK)usleep(100000);
 printf("USB gate state %d after %d ticks\n",r1_usb_poll(0),i);fflush(stdout);
 if(r1_usb_poll(0)!=LINK_CLOCK || kill(p,SIGSTOP))return 3;
 sleep(2);
 int stale=r1_usb_poll(1);r1_usb_close();
 kill(p,SIGKILL);waitpid(p,NULL,0);
 if(stale!=LINK_BUSY || r1_usb_poll(0)!=LINK_BUSY)return 4;
 puts("USB gated, stalled and exited PASS");
 return 0;
}
