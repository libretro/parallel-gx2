#ifndef COREINIT_OS_SYSINFO_H
#define COREINIT_OS_SYSINFO_H

/* OSGetSystemInfo's record (0x20 bytes, the console's layout, big-endian):
 * the bus and core clocks, the timer ticks since 2000, each core's L2 and
 * the core to bus clock ratio. C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define OS_SYSINFO_SIZE 0x20

#define OS_SYSINFO_BUS_CLOCK  248625000u
#define OS_SYSINFO_CORE_CLOCK 1243125000u

/* the record from the core cycles since 2000 (twenty to a timer tick) */
void os_sysinfo_init(uint8_t *rec, uint64_t cycles_since_2000);

RETRO_END_DECLS

#endif
