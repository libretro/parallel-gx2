#ifndef COREINIT_OS_COROUTINE_H
#define COREINIT_OS_COROUTINE_H

/* The guest's coroutines (OSCoroutine, 0x180 bytes in the console's layout
 * in guest memory; base is where guest address 0 sits): what a switch keeps
 * of the registers - lr, cr, gqr1, r1, r2, r13, r14 to r31 and both halves
 * of f14 to f31. gpr is the 32 gprs, fpr the 32 fprs as pairs (ps0 then
 * ps1). A coroutine at 0 or running past the guest's 4 GiB is refused.
 * C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define OS_COROUTINE_SIZE 0x180

bool os_coroutine_valid(uint32_t co);

bool os_coroutine_init(uint8_t *base, uint32_t co, uint32_t lr, uint32_t sp);

bool os_coroutine_save(uint8_t *base, uint32_t co, uint32_t lr, uint32_t cr,
      uint32_t gqr1, const uint32_t *gpr, const uint64_t *fpr);

bool os_coroutine_load(uint8_t *base, uint32_t co, uint32_t *lr,
      uint32_t *cr, uint32_t *gqr1, uint32_t *gpr, uint64_t *fpr);

RETRO_END_DECLS

#endif
