/* Copyright (C) 2026 The RetroArch team
 *
 * The texture format a Latte surface format is held in on the host, and
 * the decoder that fills it: one choice for every renderer, from what the
 * device can take (LATTE_CAP_*). The host format is named by its Vulkan
 * value; Direct3D takes it through d3d11_format_from_vk.
 * C89.
 */

#ifndef LATTE_FORMAT_H__
#define LATTE_FORMAT_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Latte::E_GX2SURFFMT's values the choice names (LatteReg.h) */
enum
{
   LATTE_FMT_A1_B5_G5_R5_UNORM = 0xC,
   LATTE_FMT_A2_B10_G10_R10_UNORM = 0x1B,
   LATTE_FMT_BC1_SRGB = 0x431,
   LATTE_FMT_BC1_UNORM = 0x31,
   LATTE_FMT_BC2_SRGB = 0x432,
   LATTE_FMT_BC2_UNORM = 0x32,
   LATTE_FMT_BC3_SRGB = 0x433,
   LATTE_FMT_BC3_UNORM = 0x33,
   LATTE_FMT_BC4_SNORM = 0x234,
   LATTE_FMT_BC4_UNORM = 0x34,
   LATTE_FMT_BC5_SNORM = 0x235,
   LATTE_FMT_BC5_UNORM = 0x35,
   LATTE_FMT_D16_UNORM = 0x5,
   LATTE_FMT_D24_S8_FLOAT = 0x811,
   LATTE_FMT_D24_S8_UNORM = 0x11,
   LATTE_FMT_D32_FLOAT = 0x80E,
   LATTE_FMT_D32_S8_FLOAT = 0x81C,
   LATTE_FMT_R10_G10_B10_A2_SNORM = 0x219,
   LATTE_FMT_R10_G10_B10_A2_SRGB = 0x419,
   LATTE_FMT_R10_G10_B10_A2_UNORM = 0x19,
   LATTE_FMT_R11_G11_B10_FLOAT = 0x816,
   LATTE_FMT_R16_FLOAT = 0x806,
   LATTE_FMT_R16_G16_B16_A16_FLOAT = 0x820,
   LATTE_FMT_R16_G16_B16_A16_SNORM = 0x21F,
   LATTE_FMT_R16_G16_B16_A16_UINT = 0x11F,
   LATTE_FMT_R16_G16_B16_A16_UNORM = 0x1F,
   LATTE_FMT_R16_G16_FLOAT = 0x810,
   LATTE_FMT_R16_G16_UNORM = 0xF,
   LATTE_FMT_R16_SNORM = 0x205,
   LATTE_FMT_R16_UINT = 0x105,
   LATTE_FMT_R16_UNORM = 0x5,
   LATTE_FMT_R24_X8_UNORM = 0x11,
   LATTE_FMT_R32_FLOAT = 0x80E,
   LATTE_FMT_R32_G32_B32_A32_FLOAT = 0x823,
   LATTE_FMT_R32_G32_B32_A32_UINT = 0x122,
   LATTE_FMT_R32_G32_FLOAT = 0x81E,
   LATTE_FMT_R32_G32_UINT = 0x11D,
   LATTE_FMT_R32_UINT = 0x10D,
   LATTE_FMT_R32_X8_FLOAT = 0x81C,
   LATTE_FMT_R4_G4_B4_A4_UNORM = 0xB,
   LATTE_FMT_R4_G4_UNORM = 0x2,
   LATTE_FMT_R5_G5_B5_A1_UNORM = 0xA,
   LATTE_FMT_R5_G6_B5_UNORM = 0x8,
   LATTE_FMT_R8_G8_B8_A8_SINT = 0x31A,
   LATTE_FMT_R8_G8_B8_A8_SNORM = 0x21A,
   LATTE_FMT_R8_G8_B8_A8_SRGB = 0x41A,
   LATTE_FMT_R8_G8_B8_A8_UINT = 0x11A,
   LATTE_FMT_R8_G8_B8_A8_UNORM = 0x1A,
   LATTE_FMT_R8_G8_SNORM = 0x207,
   LATTE_FMT_R8_G8_UNORM = 0x7,
   LATTE_FMT_R8_SNORM = 0x201,
   LATTE_FMT_R8_UINT = 0x101,
   LATTE_FMT_R8_UNORM = 0x1,
   LATTE_FMT_X24_G8_UINT = 0x111,
   LATTE_FMT_BIT_SRGB = 0x400
};

/* The TextureDecoder classes (LatteTextureLoader.h) */
enum latte_decoder
{
   LATTE_DEC_NONE = 0,
   LATTE_DEC_A1_B5_G5_R5_UNORM_VULKAN,
   LATTE_DEC_A1_B5_G5_R5_UNORM_VULKAN_TO_RGBA8,
   LATTE_DEC_BC1,
   LATTE_DEC_BC1_RGB5A1,
   LATTE_DEC_BC1_RGBA8,
   LATTE_DEC_BC2,
   LATTE_DEC_BC2_RGBA8,
   LATTE_DEC_BC3,
   LATTE_DEC_BC3_RGBA8,
   LATTE_DEC_BC4,
   LATTE_DEC_BC4_R8,
   LATTE_DEC_BC5,
   LATTE_DEC_BC5_RG8,
   LATTE_DEC_D24_S8,
   LATTE_DEC_D32_S8_UINT_X24,
   LATTE_DEC_NULLDATA64,
   LATTE_DEC_R10_G10_B10_A2_SNORM_TO_RGBA16,
   LATTE_DEC_R10_G10_B10_A2_UNORM,
   LATTE_DEC_R11_G11_B10_FLOAT,
   LATTE_DEC_R16_FLOAT,
   LATTE_DEC_R16_G16,
   LATTE_DEC_R16_G16_B16_A16,
   LATTE_DEC_R16_G16_B16_A16_FLOAT,
   LATTE_DEC_R16_G16_B16_A16_UINT,
   LATTE_DEC_R16_G16_FLOAT,
   LATTE_DEC_R16_SNORM,
   LATTE_DEC_R16_UINT,
   LATTE_DEC_R16_UNORM,
   LATTE_DEC_R24_X8,
   LATTE_DEC_R32_FLOAT,
   LATTE_DEC_R32_G32_B32_A32_FLOAT,
   LATTE_DEC_R32_G32_B32_A32_UINT,
   LATTE_DEC_R32_G32_FLOAT,
   LATTE_DEC_R32_G32_UINT,
   LATTE_DEC_R32_UINT,
   LATTE_DEC_R4G4B4A4_UNORM_TO_RGBA8,
   LATTE_DEC_R4G4_UNORM_TO_RGBA8,
   LATTE_DEC_R4_G4,
   LATTE_DEC_R4_G4_B4_A4_UNORM,
   LATTE_DEC_R4_G4_UNORM_TO_ABGR4,
   LATTE_DEC_R5G6B5_UNORM_TO_RGBA8,
   LATTE_DEC_R5_G5_B5_A1_UNORM_SWAPPEDRB,
   LATTE_DEC_R5_G5_B5_A1_UNORM_SWAPPEDRB_TO_RGBA8,
   LATTE_DEC_R5_G6_B5_SWAPPEDRB,
   LATTE_DEC_R8,
   LATTE_DEC_R8_G8,
   LATTE_DEC_R8_G8_B8_A8,
   LATTE_DEC_R8_UINT,
   LATTE_DEC_X24_G8_UINT,
   LATTE_DEC_COUNT
};

/* What the device can take */
#define LATTE_CAP_A1R5G5B5_UNORM_PACK (1u << 0)
#define LATTE_CAP_BC1 (1u << 1)
#define LATTE_CAP_BC2 (1u << 2)
#define LATTE_CAP_BC3 (1u << 3)
#define LATTE_CAP_BC4 (1u << 4)
#define LATTE_CAP_BC5 (1u << 5)
#define LATTE_CAP_D24_UNORM_S8_UINT (1u << 6)
#define LATTE_CAP_R4G4_UNORM_PACK (1u << 7)
#define LATTE_CAP_R4G4B4A4_UNORM_PACK (1u << 8)
#define LATTE_CAP_R5G5B5A1_UNORM_PACK (1u << 9)
#define LATTE_CAP_R5G6B5_UNORM_PACK (1u << 10)
/* the narrowed BC1 fallback is asked for (where BC1 must be decompressed) */
#define LATTE_CAP_NARROW_BC1 (1u << 11)

typedef struct
{
   uint32_t vk_format;   /* VkFormat */
   uint32_t vk_aspect;   /* VkImageAspectFlags */
   uint8_t decoder;      /* enum latte_decoder */
   uint8_t alternate;    /* the host format is not the surface's own */
   uint8_t unsupported;  /* no host format: a placeholder (depth) or none */
} latte_format_choice;

void latte_format_choose(uint32_t format, int isDepth, uint32_t caps, latte_format_choice *out);

/* A texture's component select (0 to 3 a channel, 4 zero, 5 one, 6 and 7
 * zero) as the host format chosen for @format holds its channels */
uint32_t latte_format_comp_sel(uint32_t format, uint32_t sel);
/* The four selects of a sampler's swizzle (SQ_TEX_RESOURCE_WORD4's DST_SEL,
 * bits 16 to 27), adjusted so, three bits each from bit 0: what a renderer
 * whose views cannot swizzle hands the shader (uf_tex<N>Swizzle) */
uint32_t latte_format_swizzle(uint32_t format, uint32_t word4);

#ifdef __cplusplus
}
#endif

#endif
