#ifndef COMMON_EXCEPTIONHANDLER_ELF_SYMBOLS_H
#define COMMON_EXCEPTIONHANDLER_ELF_SYMBOLS_H

/* A function's name from an ELF file's own symbol table (.symtab), for a
 * backtrace frame the dynamic symbols do not name. The file is mapped,
 * looked through with every offset checked against its size, and
 * unmapped. C89. */

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* The function in the file at path holding offset (as the module is laid
 * out from address 0): its name into name, and offset's distance from its
 * start. False when the file cannot be read, has no symbol table, or no
 * function holds the offset. */
bool elf_symbol_lookup(const char *path, uint64_t offset,
      char *name, size_t size, uint64_t *from_start);

/* the same over a file already in memory */
bool elf_symbol_lookup_mem(const uint8_t *data, size_t len, uint64_t offset,
      char *name, size_t size, uint64_t *from_start);

RETRO_END_DECLS

#endif
