#include "motor.h"
#include <assert.h>
#include <stdio.h>
struct state {int pins[7],steps,fail,busy;};
static int safe(void *c){return 1-((struct state*)c)->busy;}
static int pin(void *c,enum motor_pin p,int v) {
    struct state *s=c;
    if(p==STEP && v){
        assert(!s->pins[ENN] && s->pins[VM] && !s->pins[STEP]);
        if(++s->steps==s->fail) return -1;
    }
    s->pins[p]=v;return 0;
}
static int delay(void *c,unsigned t){(void)c;assert(t==50||t==360||t==10000||t==2000000);return 0;}
int main(void){
    struct state s={0};struct motor m={&s,safe,pin,delay,0,0};
    assert(swivel(&m,0) && !swivel_home(&m) && m.angle==90 && s.steps==1620);
    assert(swivel(&m,181) && swivel(&m,-1));
    assert(!swivel(&m,180) && !swivel(&m,180) && s.steps==2160);
    assert(!swivel(&m,0) && !swivel(&m,90) && s.steps==3780);
    s.busy=1;assert(swivel(&m,0) && s.steps==3780);s.busy=0;
    s.busy=2;assert(swivel(&m,180) && swivel_home(&m) && s.steps==3780 && m.known);s.busy=0;
    s.fail=s.steps+31;assert(swivel(&m,0) && !m.known && !s.pins[VM] && s.pins[ENN]);
    assert(swivel(&m,90));
    puts("PASS MS35774 home, front, rear, park, power interlock and interrupted travel");
}
