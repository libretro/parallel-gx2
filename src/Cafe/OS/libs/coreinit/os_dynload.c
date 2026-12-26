/* OSDynLoad's module names and records (os_dynload.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "os_dynload.h"

void os_module_name(const char *path, char *out, uint32_t size)
{
   const char *name = strrchr(path, '/');
   const char *dot;
   size_t len;
   name = name ? name + 1 : path;
   dot  = strrchr(name, '.');
   len  = dot ? (size_t)(dot - name) : strlen(name);
   if (len > size - 1)
      len = size - 1;
   memcpy(out, name, len);
   out[len] = '\0';
}

void os_dynload_info(uint8_t *out, uint32_t name,
      uint32_t text_mapped, uint32_t text_linked, uint32_t text_size,
      uint32_t data_mapped, uint32_t data_linked, uint32_t data_size)
{
   retro_set_unaligned_32be(out + 0x00, name);
   retro_set_unaligned_32be(out + 0x04, text_mapped);
   retro_set_unaligned_32be(out + 0x08, text_mapped - text_linked);
   retro_set_unaligned_32be(out + 0x0C, text_size);
   retro_set_unaligned_32be(out + 0x10, data_mapped);
   retro_set_unaligned_32be(out + 0x14, data_mapped - data_linked);
   retro_set_unaligned_32be(out + 0x18, data_size);
   retro_set_unaligned_32be(out + 0x1C, data_mapped);
   retro_set_unaligned_32be(out + 0x20, data_mapped - data_linked);
   retro_set_unaligned_32be(out + 0x24, data_size);
}
