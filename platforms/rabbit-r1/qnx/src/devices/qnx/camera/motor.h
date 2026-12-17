#pragma once
enum motor_pin {VM, ENN, DIR, STEP, PDN, MS1, MS2};
struct motor {
    void *ctx;
    int (*safe)(void *); /* exactly 1 for exclusive pins, motor supply safe, sensor off */
    int (*pin)(void *,enum motor_pin,int);
    int (*delay)(void *,unsigned);
    int angle,known;
};
int swivel(struct motor *,int angle);
int swivel_home(struct motor *);
