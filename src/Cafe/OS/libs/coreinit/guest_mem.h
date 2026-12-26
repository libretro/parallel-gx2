#ifndef COREINIT_GUEST_MEM_H
#define COREINIT_GUEST_MEM_H

/* coreinit's memory calls on guest memory (base is where guest address 0
 * sits; addresses are guest addresses): the cache lines a range covers,
 * whether a range is the locked cache's, and copies and fills - everything
 * cut at the guest's 4 GiB. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* the 32-byte lines from the one addr is in to the one addr + size - 1 is
 * in (one line for a size of 0 off a line's start, none at it); the first
 * and the bytes they span, up to the end of the space */
uint32_t gmem_lines(uint32_t addr, uint32_t size, uint32_t *start);

/* the range within 0xE8000000 - 0xEC000000 */
bool gmem_dc_valid(uint32_t start, uint32_t range);

/* size cut so that addr + size is at most the end of the space */
uint32_t gmem_fit(uint32_t addr, uint32_t size);

/* the bytes copied (overlapping ranges as memmove; both ranges cut at the
 * end) or set */
uint32_t gmem_move(uint8_t *base, uint32_t dst, uint32_t src, uint32_t size);
uint32_t gmem_set(uint8_t *base, uint32_t dst, int value, uint32_t size);

RETRO_END_DECLS

#endif
