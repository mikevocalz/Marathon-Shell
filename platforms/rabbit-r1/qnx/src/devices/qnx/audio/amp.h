#pragma once
#include <stdint.h>
/* I2C0 and hardware enable are held for this entire operation. */
struct r1_amp {
    void *ctx;
    int (*owned)(void *);
    int (*read)(void *,uint8_t address,uint8_t reg,uint8_t *value);
    int (*write)(void *,uint8_t address,uint8_t reg,uint8_t value);
    int (*delay_us)(void *,unsigned);
    void (*disable)(void *);
};
int r1_amp_profile(void *,int music);
