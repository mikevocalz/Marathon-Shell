#pragma once
#include "discovery.h"
#include <stddef.h>
#include <qwdi_msg_2_11.h>

/* Call from the serialized radio worker, never concurrently with Settings.
 * The caller supplies aligned native QWDI message storage. Responses are
 * usable only on success. No DMA pointers cross the socket boundary. */
int soc1_qwdi_passive(struct scan_worker *,const QwdiScanReq_t *,uint64_t,
                      void *,size_t,QwdiGetScanResultsSizeRsp_t *);
