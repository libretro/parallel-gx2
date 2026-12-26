#ifndef COREINIT_OS_DYNLOAD_H
#define COREINIT_OS_DYNLOAD_H

/* OSDynLoad's pieces that are not the loader: a module's name from the
 * path a title asks for, and the record (OSDynLoad_NotifyData, 0x28 bytes
 * in the console's layout, big-endian) a notify callback and
 * OSDynLoad_GetRPLInfo give of a module - its name and where its text and
 * data were mapped, how far from where they were linked and how big; its
 * read-only data is its data. C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define OS_DYNLOAD_INFO_SIZE 0x28

/* the path after its last '/', up to its last '.', cut to size - 1 bytes
 * and ended with 0 (size of at least 1) */
void os_module_name(const char *path, char *out, uint32_t size);

void os_dynload_info(uint8_t *out, uint32_t name,
      uint32_t text_mapped, uint32_t text_linked, uint32_t text_size,
      uint32_t data_mapped, uint32_t data_linked, uint32_t data_size);

RETRO_END_DECLS

#endif
