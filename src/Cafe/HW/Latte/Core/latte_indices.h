#ifndef LATTE_INDICES_H
#define LATTE_INDICES_H

/* A draw's indices as the host's API takes them: the guest's 16- or 32-bit
 * indices, either endian, or none (generated), turned to the host's endian
 * and, for the primitives the host does not draw, to ones it does - quads
 * and quad strips to triangles, a line loop to a strip back to its start
 * and (for the APIs without fans) a triangle fan to a strip - with the
 * largest index, the primitive restart index left out where it is the
 * largest. C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* the guest's index types (VGT_DMA_INDEX_TYPE) and none */
#define LIDX_U16_LE 0
#define LIDX_U32_LE 1
#define LIDX_U16_BE 4
#define LIDX_U32_BE 9
#define LIDX_AUTO   0xFFFF

/* the primitives turned (VGT_PRIMITIVE_TYPE) */
#define LIDX_TRIANGLE_FAN 0x05
#define LIDX_LINE_LOOP    0x12
#define LIDX_QUADS        0x13
#define LIDX_QUAD_STRIP   0x14

/* the vector paths the host may take */
#define LIDX_SIMD_NONE  0
#define LIDX_SIMD_SSE41 1
#define LIDX_SIMD_AVX2  2

typedef struct
{
   uint32_t index_max;
   uint32_t out_count;
   /* the host's index size: 0 none, 2 or 4 bytes */
   uint32_t out_size;
} lidx_result_t;

/* the bytes the host's indices take, 0 for none (drawn without); fans
 * turned when fan_strip */
uint64_t lidx_output_size(uint32_t prim, uint32_t type, uint32_t count,
      int fan_strip);

/* the indices into out (lidx_output_size bytes), r what they are */
void lidx_decode(const void *in, uint32_t type, uint32_t count,
      uint32_t prim, int fan_strip, uint32_t restart, int simd, void *out,
      lidx_result_t *r);

RETRO_END_DECLS

#endif
