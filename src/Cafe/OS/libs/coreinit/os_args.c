/* The arguments of a title's entry point (os_args.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "os_args.h"

void os_args_clear(uint8_t *blk)
{
   memset(blk, 0, OS_ARGS_SIZE);
}

bool os_args_add(uint8_t *blk, uint32_t addr, uint32_t *used,
      const char *arg, uint32_t len)
{
   uint32_t argc = retro_get_unaligned_32be(blk + OS_ARGS_ARGC);
   if (argc >= OS_ARGS_MAX || *used > OS_ARGS_STORE
         || (uint64_t)len + 1 > OS_ARGS_STORE - *used)
      return false;
   memcpy(blk + OS_ARGS_STORAGE + *used, arg, len);
   blk[OS_ARGS_STORAGE + *used + len] = '\0';
   retro_set_unaligned_32be(blk + 4 * argc, addr + OS_ARGS_STORAGE + *used);
   retro_set_unaligned_32be(blk + OS_ARGS_ARGC, argc + 1);
   *used += len + 1;
   return true;
}

bool os_args_build(uint8_t *blk, uint32_t addr, const char *path,
      const char *argstr)
{
   const char *name = strrchr(path, '/');
   const char *t;
   uint32_t used = 0;
   bool all;
   os_args_clear(blk);
   name = name ? name + 1 : path;
   all  = os_args_add(blk, addr, &used, name, (uint32_t)strlen(name));
   if (!argstr || !*argstr)
      return all;
   t = strstr(argstr, ".rpx");
   if (!t)
      return all;
   t += 4;
   for (;;)
   {
      uint32_t len = 0;
      while (*t == ' ')
         t++;
      if (!*t)
         break;
      while (t[len] && t[len] != ' ')
         len++;
      if (!os_args_add(blk, addr, &used, t, len))
         all = false;
      t += len;
   }
   return all;
}
