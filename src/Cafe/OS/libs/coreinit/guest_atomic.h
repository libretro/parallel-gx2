#ifndef COREINIT_GUEST_ATOMIC_H
#define COREINIT_GUEST_ATOMIC_H

/* The guest's OS*Atomic: read-modify-writes of a big-endian word of guest
 * memory, as one atomic access of the host's to it (a 32-bit word at a
 * 4-byte address, a 64-bit one at an 8-byte address), each returning the
 * word as it was. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

uint32_t gatomic_load32(void *mem);
uint32_t gatomic_swap32(void *mem, uint32_t v);
/* prev (if not NULL): the word as it was, whether or not it was swapped */
bool gatomic_cas32(void *mem, uint32_t expected, uint32_t v, uint32_t *prev);
uint32_t gatomic_add32(void *mem, uint32_t v);

uint64_t gatomic_get64(void *mem);
uint64_t gatomic_swap64(void *mem, uint64_t v);
bool gatomic_cas64(void *mem, uint64_t expected, uint64_t v, uint64_t *prev);
uint64_t gatomic_add64(void *mem, uint64_t v);
uint64_t gatomic_and64(void *mem, uint64_t v);
uint64_t gatomic_or64(void *mem, uint64_t v);

RETRO_END_DECLS

#endif
