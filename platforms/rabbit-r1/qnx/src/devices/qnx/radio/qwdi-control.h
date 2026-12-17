#pragma once
#include "qwdi-scan.h"
#include "tap.h"
struct soc1_control;
/* All dispatch and radio operations belong to a single serialized worker.
 * The radio, stack and DMA grants outlive this object. */
struct soc1_control *soc1_control_open(struct soc1_discovery *);
int soc1_control_poll(struct soc1_control *);
void soc1_control_close(struct soc1_control *);

/* Pump one pre-authorization turn from the serialized station worker.
 * The owner must revoke the channel before replacing the peer. */
int soc1_control_eapol(struct soc1_control *,const struct soc1_join *);
