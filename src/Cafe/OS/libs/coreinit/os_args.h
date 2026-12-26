#ifndef COREINIT_OS_ARGS_H
#define COREINIT_OS_ARGS_H

/* The arguments coreinit hands a title's entry point, in a block of guest
 * memory (blk on the host, at guest address addr): argv's 32 big-endian
 * pointers, argc, then the 4 KiB the strings are kept in. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define OS_ARGS_MAX     32
#define OS_ARGS_ARGC    0x80
#define OS_ARGS_STORAGE 0x84
#define OS_ARGS_STORE   0x1000
#define OS_ARGS_SIZE    (OS_ARGS_STORAGE + OS_ARGS_STORE)

/* none, and nothing kept */
void os_args_clear(uint8_t *blk);

/* the first len bytes of arg after those there, *used the storage's bytes
 * in use; false (nothing changed) once argv or the storage is full */
bool os_args_add(uint8_t *blk, uint32_t addr, uint32_t *used,
      const char *arg, uint32_t len);

/* the block from the executable's path (its file name the first argument)
 * and the launch's argument string (the words after its ".rpx", split at
 * spaces); false when one did not fit */
bool os_args_build(uint8_t *blk, uint32_t addr, const char *path,
      const char *argstr);

RETRO_END_DECLS

#endif
