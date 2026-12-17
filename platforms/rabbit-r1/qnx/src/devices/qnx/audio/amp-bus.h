#pragma once
#include "amp.h"
#include "../camera/bus.h"
/* Single exclusive bus lease covering the amplifier and other I2C0 clients.
 * The independent power-disable callback must remain usable after I2C fails. */
struct amp_bus {
    struct r1_cam_bus bus;
    int (*delay)(void *,unsigned);
    void (*power_off)(void *);
    int (*holds_power)(void *);
};
int r1_bind_amp(struct r1_amp *,struct amp_bus *,const void *,size_t);
