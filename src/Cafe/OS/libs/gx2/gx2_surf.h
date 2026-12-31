#ifndef GX2_SURF_H
#define GX2_SURF_H

/* A GX2Surface's size, alignment, mip levels and swizzle (C89). The
 * surface is the guest's, 0x74 bytes of big-endian words as GX2_Surface.h
 * lays it out. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2S_SIZE        0x74
#define GX2S_MIP_OFFSETS 13
#define GX2S_MAX_LEVELS  (GX2S_MIP_OFFSETS + 1) /* the base and 13 mips */

/* GX2CalcSurfaceSizeAndAlignment; true where the surface was not set up (a
 * value no surface has) and was made a placeholder first */
bool gx2s_calc_size(uint8_t *surface);

uint32_t gx2s_mip_pitch(const uint8_t *surface, uint32_t level);
uint32_t gx2s_mip_slice_size(const uint8_t *surface, uint32_t level);
uint32_t gx2s_swizzle_offset(const uint8_t *surface, uint32_t level);
uint32_t gx2s_swizzle(const uint8_t *surface);
void gx2s_set_swizzle(uint8_t *surface, uint32_t swizzle);

/* a format's (E_GX2SURFFMT) bits per pixel, per block's pixel compressed */
uint32_t gx2s_format_bits(uint32_t format);
bool gx2s_is_compressed(uint32_t format);
/* the color buffer export format of a format: 1 normalized, 0 full */
uint32_t gx2s_export_format(uint32_t format);

RETRO_END_DECLS

#endif
