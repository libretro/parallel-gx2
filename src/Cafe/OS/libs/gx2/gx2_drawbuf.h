#ifndef GX2_DRAWBUF_H
#define GX2_DRAWBUF_H

/* GX2's draw and GX2R buffer computations (C89): the indices of an
 * immediate draw as the command buffer takes them, an attribute buffer's
 * resource words, a GX2R buffer's size and alignment. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* the most index words a packet takes, the count and a word before them */
#define GX2D_IMMEDIATE_MAX (0x4000 - 2)

#define GX2D_IMMEDIATE_REFUSED 0xFFFFFFFFu

/* the words count indices of the type (E_INDEX_TYPE) take, two of 16 bits
 * to the word; GX2D_IMMEDIATE_REFUSED for a type that is neither 16 nor 32
 * bits or a count past GX2D_IMMEDIATE_MAX words */
uint32_t gx2d_immediate_words(uint32_t index_type, uint32_t count);
/* n of those words from the first, from the indices (guest memory), as the
 * host writes them little-endian: a pair of 16-bit indices swapped within
 * the word */
void gx2d_immediate_pack(uint32_t *out, const uint8_t *indices,
      uint32_t first, uint32_t n, uint32_t index_type);

/* the 7 resource words of an attribute buffer */
void gx2d_attrib_words(uint32_t out[7], uint32_t phys, uint32_t size,
      uint32_t stride);

/* a GX2R buffer's size allocated (its elements' bytes to 64, held to what
 * 32 bits hold) and its alignment by use */
uint32_t gx2r_allocation_size(uint32_t element_size, uint32_t element_count);
uint32_t gx2r_alignment(uint32_t res_flags);
/* the bytes an attribute buffer at offset in a buffer of size has: none
 * past its end */
uint32_t gx2r_attrib_size(uint32_t size, uint32_t offset);

RETRO_END_DECLS

#endif
