#pragma once
#include "msdc.h"
struct internal {
    struct r1_bus bus;
    struct r1_report report;
    unsigned valid;
};
int marathon_layout(const struct r1_media *);
int internal_open(struct internal *,const struct r1_bus *);
int internal_read(struct internal *,uint32_t,void *);
int internal_write(struct internal *,uint32_t,const void *);
int internal_board(struct internal *);
