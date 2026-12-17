#include "thermal.h"
int r1_temperature(struct r1_thermal *t,uint64_t stamp,int c,int b,int d) {
    if(!t) return -1;
    if((t->valid && stamp<=t->stamp) || c< -40000 || b< -40000 || d< -40000 ||
        c>125000 || b>125000 || d>150000) {t->valid=0;return -1;}
    t->shutdown|=c>=60000 || b>=90000 || d>=117000;
    t->cold=c<0 || (t->cold && c<3000);
    t->warm=c>=45000 || (t->warm && c>=43000);
    t->hot=c>=55000 || (t->hot && c>=52000);
    t->camera_blocked=b>=53000 || (t->camera_blocked && b>=48000);
    t->throttle=b>=45000 || (t->throttle && b>=44000);
    t->stamp=stamp;t->valid=1;
    return 0;
}
struct r1_limits r1_limits(const struct r1_thermal *t,uint64_t now) {
    struct r1_limits l={0};
    if(!t) return l;
    l.shutdown=t->shutdown;
    if(t->shutdown || !t->valid || now<t->stamp || now-t->stamp>=2000) return l;
    l.camera_allowed=!t->camera_blocked && !t->hot && !t->cold;
    /* Suspend charging during board throttling until the current loop and
       negotiated USB power limit are available. Never assume 1A is offered. */
    if(!t->cold && !t->hot && !t->throttle) {
        l.milliamps=t->warm?500:1000;l.millivolts=t->warm?4200:4400;
    }
    return l;
}
