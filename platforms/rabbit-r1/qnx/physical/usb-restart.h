#ifndef R1_USB_RESTART_H
#define R1_USB_RESTART_H
#include <stdint.h>

/* Private lab use only. pid.codes/1209/0001 is shared, not a unique
 * identity. Never distribute hardware with this test VID/PID. */
#define R1_TEST_VID 0x1209
#define R1_TEST_PID 0x0001
#define R1_USB_VERSION 0x0101
#define R1_USB_IDENT "R1-QNX-RAM-1"
#define R1_USB_QUERY 0x51
#define R1_USB_RESTART 0x52
#define R1_USB_TAG 0x5231
#define R1_USB_INDEX 0x514e

enum r1_link { LINK_OFF, LINK_CLOCK, LINK_ROLE, LINK_BUSY, LINK_WAIT,
               LINK_CONNECTED, LINK_READY, LINK_REQUEST };
enum r1_link r1_usb_poll(int allow_restart);
void r1_usb_close(void);
void r1_usb_disarm(void);
#endif
