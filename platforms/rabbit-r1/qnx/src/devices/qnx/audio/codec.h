#pragma once
#include "sound.h"
struct r1_codec {
    struct sound *io;
    int (*delay_us)(void *,unsigned);
    int (*clocks)(void *,int);
    int active,retired;
};
int r1_lineout(struct r1_codec *,unsigned percent);
/* Requires an exclusive capture lease. Enable only for an explicit recording. */
int r1_record_route(struct r1_codec *,int enable,int (*read_pmic)(void *,unsigned));
