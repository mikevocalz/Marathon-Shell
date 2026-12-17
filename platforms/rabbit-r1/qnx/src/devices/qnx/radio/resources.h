#ifndef MARATHON_RADIO_RESOURCES_H
#define MARATHON_RADIO_RESOURCES_H
#include <stdint.h>
#include <stddef.h>
struct soc1_resources {
    uint64_t shared, wifi, btif;
    uint32_t emi_field, peripheral_field;
};
/* Parse a complete, resolved loader tree. No authorization to enable clocks,
 * change memory protection, release reset, or issue bus transactions. */
int soc1_resources(const void *, size_t, struct soc1_resources *);
#endif
