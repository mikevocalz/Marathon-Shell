#pragma once
#include <stdint.h>
#include "usb-restart.h"
/* Private lab transport. Fixed-length frames, one EP0 transaction per read.
 * None of these requests can arm power controls or accept host payloads. */
#define R1_CONSOLE_QUERY 0x53
#define R1_CONSOLE_READ 0x54
#define R1_CONSOLE_ID "Marathon-QNX-R1/1"
#define R1_CONSOLE_DEPTH 32
enum r1_link r1_console_tick(uint64_t ms,int armed);
void r1_console_log(const char *line);
void r1_console_frame(uint8_t frame[64],uint32_t seq);
