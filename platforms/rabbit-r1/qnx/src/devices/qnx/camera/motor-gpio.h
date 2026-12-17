#pragma once
#include "motor.h"
#include <stdint.h>
#include <stddef.h>
struct r1_swivel_io {
    volatile uint32_t *gpio;
    uint64_t physical;
    size_t bytes;
    void *ctx;
    int (*exclusive)(void *);
    int (*can_move)(void *);
    int (*delay_us)(void *,unsigned);
    int retired;
};
int r1_motor_bind(struct motor *,struct r1_swivel_io *,const void *,size_t);
