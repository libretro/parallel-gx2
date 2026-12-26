/* OSGetSystemInfo's record (os_sysinfo.h). C89. */

#include <retro_endianness.h>

#include "os_sysinfo.h"

void os_sysinfo_init(uint8_t *rec, uint64_t cycles_since_2000)
{
   retro_set_unaligned_32be(rec + 0x00, OS_SYSINFO_BUS_CLOCK);
   retro_set_unaligned_32be(rec + 0x04, OS_SYSINFO_CORE_CLOCK);
   retro_set_unaligned_64be(rec + 0x08, cycles_since_2000 / 20);
   /* the L2 of cores 0, 1 (the main core's 2 MiB) and 2 */
   retro_set_unaligned_32be(rec + 0x10, 512 * 1024);
   retro_set_unaligned_32be(rec + 0x14, 2 * 1024 * 1024);
   retro_set_unaligned_32be(rec + 0x18, 512 * 1024);
   retro_set_unaligned_32be(rec + 0x1C, OS_SYSINFO_CORE_CLOCK / OS_SYSINFO_BUS_CLOCK);
}
