#pragma once
#include "resources.h"
struct soc1_board;
struct soc1_memory {
    void *tree;
    size_t bytes;
    struct soc1_resources radio;
    void *shared,*dma,*wifi,*btif;
    struct soc1_board *bound;
};
/* Zero-initialize once. Keep live until the controller has stopped. */
int soc1_memory_open(struct soc1_memory *);
int soc1_memory_bind(struct soc1_memory *,struct soc1_board *);
int soc1_memory_close(struct soc1_memory *);
