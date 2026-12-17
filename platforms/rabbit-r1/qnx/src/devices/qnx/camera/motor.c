#include "motor.h"
/* MS35774, Rabbit step_motor_ms35774.c. One owner, no overlapping moves.
 * Position is inferred from the pulse train. A partial move requires homing. */
static int set(struct motor *m,enum motor_pin p,int value) {
    return m->safe(m->ctx)!=1 || m->pin(m->ctx,p,value);
}
static int stop(struct motor *m) {
    int err=set(m,ENN,1);
    err|=set(m,STEP,0);
    err|=set(m,VM,0);
    return err;
}
int swivel(struct motor *m,int angle) {
    if(!m || !m->safe || !m->pin || !m->delay || m->known!=1 ||
       m->angle<0 || m->angle>180 || angle<0 || angle>180 || m->safe(m->ctx)!=1) return -1;
    if(angle==m->angle) return 0;
    int delta=angle-m->angle;
    m->known=0;
    int failed=set(m,DIR,delta>0) || set(m,VM,1) || m->delay(m->ctx,10000) || set(m,ENN,0);
    for(int n=6*(delta<0?-delta:delta);n && !failed;n--)
        failed=set(m,STEP,1) || m->delay(m->ctx,50) || set(m,STEP,0) || m->delay(m->ctx,360);
    if(!failed) failed=m->delay(m->ctx,50);
    if(stop(m) || failed) return -1;
    m->angle=angle;m->known=1;
    return 0;
}
int swivel_home(struct motor *m) {
    if(!m || !m->safe || !m->pin || !m->delay || m->safe(m->ctx)!=1) return -1;
    m->known=0;
    if(stop(m) || set(m,DIR,0) || set(m,PDN,0) || set(m,MS1,1) || set(m,MS2,0)) return -1;
    m->angle=180;m->known=1;
    if(swivel(m,0) || m->delay(m->ctx,2000000) || swivel(m,90)) {
        m->known=0;return -1;
    }
    return 0;
}
