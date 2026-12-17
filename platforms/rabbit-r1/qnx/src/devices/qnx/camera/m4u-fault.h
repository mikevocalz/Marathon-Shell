#ifndef MARATHON_M4U_FAULT_H
#define MARATHON_M4U_FAULT_H
#include "capture.h"
/* Identify the reporting master from an existing fault snapshot. Never
 * trigger a fault, clear the IRQ, or infer a port from the allocation tag. */
int camera_fault_port(uint32_t l2, uint32_t main_status, uint32_t address,
                      uint32_t id, uint32_t owned_iova);
#endif
