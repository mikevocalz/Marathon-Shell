#pragma once
#include <stdint.h>
struct r1_thermal {
    uint64_t stamp;
    int valid,cold,warm,hot,throttle,camera_blocked,shutdown;
};
struct r1_limits {
    unsigned milliamps,millivolts;
    int camera_allowed,shutdown;
};
/* Millidegrees Celsius, timestamps in monotonic milliseconds. These are upper
 * limits only. Charger hardware, USB input contract and board owner can veto. */
int r1_temperature(struct r1_thermal *,uint64_t stamp,int cell,int board,int die);
struct r1_limits r1_limits(const struct r1_thermal *,uint64_t now);
