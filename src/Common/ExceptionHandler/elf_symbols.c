/* A function's name from an ELF file's own symbol table (elf_symbols.h) */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <string.h>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "elf_symbols.h"

/* ELF64, as the host lays it out: offsets into the header, a section
 * header and a symbol, read with memcpy so nothing need be aligned */
#define EH_SHOFF     0x28
#define EH_SHENTSIZE 0x3A
#define EH_SHNUM     0x3C
#define EH_SIZE      0x40
#define SH_TYPE      0x04
#define SH_OFFSET    0x18
#define SH_SIZE      0x20
#define SH_LINK      0x28
#define SH_ENTSIZE   0x38
#define SH_SIZEOF    0x40
#define SYM_INFO     0x04
#define SYM_VALUE    0x08
#define SYM_SIZE     0x10
#define SYM_SIZEOF   0x18
#define SHT_SYMTAB_  2
#define STT_FUNC_    2

static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

/* [off, off + n) inside a file of len octets, without overflowing */
static bool in_file(uint64_t off, uint64_t n, size_t len)
{
   return off <= (uint64_t)len && n <= (uint64_t)len - off;
}

bool elf_symbol_lookup_mem(const uint8_t *data, size_t len, uint64_t offset,
      char *name, size_t size, uint64_t *from_start)
{
   uint64_t shoff, i;
   uint16_t shnum, shentsize;
   if (!size || len < EH_SIZE || memcmp(data, "\177ELF", 4) != 0
         || data[4] != 2 /* 64-bit */)
      return false;
   shoff     = rd64(data + EH_SHOFF);
   shentsize = rd16(data + EH_SHENTSIZE);
   shnum     = rd16(data + EH_SHNUM);
   if (shentsize < SH_SIZEOF || !in_file(shoff, (uint64_t)shnum * shentsize, len))
      return false;
   for (i = 0; i < shnum; i++)
   {
      const uint8_t *sh = data + shoff + i * shentsize;
      const uint8_t *strsh;
      uint64_t symoff, symsize, entsize, stroff, strsize, n, j;
      uint32_t link;
      if (rd32(sh + SH_TYPE) != SHT_SYMTAB_)
         continue;
      symoff  = rd64(sh + SH_OFFSET);
      symsize = rd64(sh + SH_SIZE);
      entsize = rd64(sh + SH_ENTSIZE);
      link    = rd32(sh + SH_LINK);
      if ((entsize && entsize != SYM_SIZEOF) || !in_file(symoff, symsize, len)
            || link >= shnum)
         return false;
      /* its names: the string table it links to */
      strsh   = data + shoff + (uint64_t)link * shentsize;
      stroff  = rd64(strsh + SH_OFFSET);
      strsize = rd64(strsh + SH_SIZE);
      if (!in_file(stroff, strsize, len))
         return false;
      n = symsize / SYM_SIZEOF;
      /* symbol 0 is none */
      for (j = 1; j < n; j++)
      {
         const uint8_t *sym = data + symoff + j * SYM_SIZEOF;
         const uint64_t value = rd64(sym + SYM_VALUE);
         const uint64_t fsize = rd64(sym + SYM_SIZE);
         const uint32_t sname = rd32(sym);
         const char *s;
         size_t k;
         if ((sym[SYM_INFO] & 0xF) != STT_FUNC_)
            continue;
         if (offset < value || offset - value >= fsize)
            continue;
         if (sname >= strsize)
            return false;
         /* the name, ended inside the table */
         s = (const char*)data + stroff + sname;
         for (k = 0; k + 1 < size && sname + k < strsize && s[k]; k++)
            name[k] = s[k];
         name[k] = '\0';
         if (from_start)
            *from_start = offset - value;
         return true;
      }
      return false;
   }
   return false;
}

bool elf_symbol_lookup(const char *path, uint64_t offset,
      char *name, size_t size, uint64_t *from_start)
{
#ifdef _WIN32
   (void)path;
   (void)offset;
   (void)name;
   (void)size;
   (void)from_start;
   return false;
#else
   struct stat st;
   void *map;
   bool found;
   int fd = open(path, O_RDONLY);
   if (fd < 0)
      return false;
   if (fstat(fd, &st) != 0 || st.st_size <= 0)
   {
      close(fd);
      return false;
   }
   map = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
   close(fd);
   if (map == MAP_FAILED)
      return false;
   found = elf_symbol_lookup_mem((const uint8_t*)map, (size_t)st.st_size,
         offset, name, size, from_start);
   munmap(map, (size_t)st.st_size);
   return found;
#endif
}
