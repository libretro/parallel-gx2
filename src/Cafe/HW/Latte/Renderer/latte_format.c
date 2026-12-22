/* Copyright (C) 2026 The RetroArch team
 *
 * The texture format a Latte surface format is held in on the host and its
 * decoder (latte_format.h). Vulkan's choice, by the capabilities it asked
 * the device about; other renderers pass theirs.
 * C89.
 */

#include <string.h>

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan_core.h>

#include "latte_format.h"

void latte_format_choose(uint32_t format, int isDepth, uint32_t caps, latte_format_choice *out)
{
	memset(out, 0, sizeof(*out));
	if (isDepth)
	{
		switch ((int)format)
		{
		case LATTE_FMT_D24_S8_UNORM:
			if (!(caps & LATTE_CAP_D24_UNORM_S8_UINT))
			{
				out->vk_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
				out->vk_aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
				out->decoder = LATTE_DEC_NULLDATA64;
				out->alternate = 1;
			}
			else
			{
				out->vk_format = VK_FORMAT_D24_UNORM_S8_UINT;
				out->vk_aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
				out->decoder = LATTE_DEC_D24_S8;
			}
			break;
		case LATTE_FMT_D24_S8_FLOAT:
			/* alternative format */
			out->vk_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
			out->vk_aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
			out->decoder = LATTE_DEC_NULLDATA64;
			out->alternate = 1;
			break;
		case LATTE_FMT_D32_FLOAT:
			out->vk_format = VK_FORMAT_D32_SFLOAT;
			out->vk_aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
			out->decoder = LATTE_DEC_R32_FLOAT;
			break;
		case LATTE_FMT_D16_UNORM:
			out->vk_format = VK_FORMAT_D16_UNORM;
			out->vk_aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
			out->decoder = LATTE_DEC_R16_UNORM;
			break;
		case LATTE_FMT_D32_S8_FLOAT:
			out->vk_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
			out->vk_aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
			out->decoder = LATTE_DEC_D32_S8_UINT_X24;
			break;
		default:
			out->unsupported = 1;
			/* default to placeholder format */
			out->vk_format = VK_FORMAT_D16_UNORM;
			out->vk_aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
			out->decoder = LATTE_DEC_NONE;
			out->alternate = 1;
			break;
		}
	}
	else
	{
		out->vk_aspect = VK_IMAGE_ASPECT_COLOR_BIT;
		if (format == (LATTE_FMT_R16_G16_B16_A16_FLOAT | LATTE_FMT_BIT_SRGB)) /* Seen in Sonic Transformed level Starry Speedway. SRGB should just be ignored for native float formats? */
			format = LATTE_FMT_R16_G16_B16_A16_FLOAT;
		switch ((int)format)
		{
			/* RGBA formats */
		case LATTE_FMT_R32_G32_B32_A32_FLOAT:
			out->vk_format = VK_FORMAT_R32G32B32A32_SFLOAT;
			out->decoder = LATTE_DEC_R32_G32_B32_A32_FLOAT;
			break;
		case LATTE_FMT_R32_G32_B32_A32_UINT:
			out->vk_format = VK_FORMAT_R32G32B32A32_UINT;
			out->decoder = LATTE_DEC_R32_G32_B32_A32_UINT;
			break;
		case LATTE_FMT_R16_G16_B16_A16_FLOAT:
			out->vk_format = VK_FORMAT_R16G16B16A16_SFLOAT;
			out->decoder = LATTE_DEC_R16_G16_B16_A16_FLOAT;
			break;
		case LATTE_FMT_R16_G16_B16_A16_UINT:
			out->vk_format = VK_FORMAT_R16G16B16A16_UINT;
			out->decoder = LATTE_DEC_R16_G16_B16_A16_UINT;
			break;
		case LATTE_FMT_R16_G16_B16_A16_UNORM:
			out->vk_format = VK_FORMAT_R16G16B16A16_UNORM;
			out->decoder = LATTE_DEC_R16_G16_B16_A16;
			break;
		case LATTE_FMT_R16_G16_B16_A16_SNORM:
			out->vk_format = VK_FORMAT_R16G16B16A16_SNORM;
			out->decoder = LATTE_DEC_R16_G16_B16_A16;
			break;
		case LATTE_FMT_R8_G8_B8_A8_UNORM:
			out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
			out->decoder = LATTE_DEC_R8_G8_B8_A8;
			break;
		case LATTE_FMT_R8_G8_B8_A8_SNORM:
			out->vk_format = VK_FORMAT_R8G8B8A8_SNORM;
			out->decoder = LATTE_DEC_R8_G8_B8_A8;
			break;
		case LATTE_FMT_R8_G8_B8_A8_SRGB:
			out->vk_format = VK_FORMAT_R8G8B8A8_SRGB;
			out->decoder = LATTE_DEC_R8_G8_B8_A8;
			break;
		case LATTE_FMT_R8_G8_B8_A8_UINT:
			out->vk_format = VK_FORMAT_R8G8B8A8_UINT;
			out->decoder = LATTE_DEC_R8_G8_B8_A8;
			break;
		case LATTE_FMT_R8_G8_B8_A8_SINT:
			out->vk_format = VK_FORMAT_R8G8B8A8_SINT;
			out->decoder = LATTE_DEC_R8_G8_B8_A8;
			break;
			/* RG formats */
		case LATTE_FMT_R32_G32_FLOAT:
			out->vk_format = VK_FORMAT_R32G32_SFLOAT;
			out->decoder = LATTE_DEC_R32_G32_FLOAT;
			break;
		case LATTE_FMT_R32_G32_UINT:
			out->vk_format = VK_FORMAT_R32G32_UINT;
			out->decoder = LATTE_DEC_R32_G32_UINT;
			break;
		case LATTE_FMT_R16_G16_UNORM:
			out->vk_format = VK_FORMAT_R16G16_UNORM;
			out->decoder = LATTE_DEC_R16_G16;
			break;
		case LATTE_FMT_R16_G16_FLOAT:
			out->vk_format = VK_FORMAT_R16G16_SFLOAT;
			out->decoder = LATTE_DEC_R16_G16_FLOAT;
			break;
		case LATTE_FMT_R8_G8_UNORM:
			out->vk_format = VK_FORMAT_R8G8_UNORM;
			out->decoder = LATTE_DEC_R8_G8;
			break;
		case LATTE_FMT_R8_G8_SNORM:
			out->vk_format = VK_FORMAT_R8G8_SNORM;
			out->decoder = LATTE_DEC_R8_G8;
			break;
		case LATTE_FMT_R4_G4_UNORM:
			if (!(caps & LATTE_CAP_R4G4_UNORM_PACK))
			{
				if (!(caps & LATTE_CAP_R4G4B4A4_UNORM_PACK))
				{
					out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
					out->decoder = LATTE_DEC_R4G4_UNORM_TO_RGBA8;
					out->alternate = 1;
				}
				else
				{
					out->vk_format = VK_FORMAT_R4G4B4A4_UNORM_PACK16;
					out->decoder = LATTE_DEC_R4_G4_UNORM_TO_ABGR4;
					out->alternate = 1;
				}
			}
			else
			{
				out->vk_format = VK_FORMAT_R4G4_UNORM_PACK8;
				out->decoder = LATTE_DEC_R4_G4;
				out->alternate = 1; /* R and G swapped? */
			}
			break;
			/* R formats */
		case LATTE_FMT_R32_FLOAT:
			out->vk_format = VK_FORMAT_R32_SFLOAT;
			out->decoder = LATTE_DEC_R32_FLOAT;
			break;
		case LATTE_FMT_R32_UINT:
			out->vk_format = VK_FORMAT_R32_UINT;
			out->decoder = LATTE_DEC_R32_UINT;
			break;
		case LATTE_FMT_R16_FLOAT:
			out->vk_format = VK_FORMAT_R16_SFLOAT;
			out->decoder = LATTE_DEC_R16_FLOAT;
			break;
		case LATTE_FMT_R16_UNORM:
			out->vk_format = VK_FORMAT_R16_UNORM;
			out->decoder = LATTE_DEC_R16_UNORM;
			break;
		case LATTE_FMT_R16_SNORM:
			out->vk_format = VK_FORMAT_R16_SNORM;
			out->decoder = LATTE_DEC_R16_SNORM;
			break;
		case LATTE_FMT_R16_UINT:
			out->vk_format = VK_FORMAT_R16_UINT;
			out->decoder = LATTE_DEC_R16_UINT;
			break;
		case LATTE_FMT_R8_UNORM:
			out->vk_format = VK_FORMAT_R8_UNORM;
			out->decoder = LATTE_DEC_R8;
			break;
		case LATTE_FMT_R8_SNORM:
			out->vk_format = VK_FORMAT_R8_SNORM;
			out->decoder = LATTE_DEC_R8;
			break;
		case LATTE_FMT_R8_UINT:
			out->vk_format = VK_FORMAT_R8_UINT;
			out->decoder = LATTE_DEC_R8_UINT;
			break;
			/* special formats */
		case LATTE_FMT_R5_G6_B5_UNORM:
			if (!(caps & LATTE_CAP_R5G6B5_UNORM_PACK))
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
				out->decoder = LATTE_DEC_R5G6B5_UNORM_TO_RGBA8;
				out->alternate = 1;
			}
			else
			{
				/* Vulkan has R in MSB, GPU7 has it in LSB */
				out->vk_format = VK_FORMAT_R5G6B5_UNORM_PACK16;
				out->decoder = LATTE_DEC_R5_G6_B5_SWAPPEDRB;
				out->alternate = 1;
			}
			break;
		case LATTE_FMT_R5_G5_B5_A1_UNORM:
			if (!(caps & LATTE_CAP_A1R5G5B5_UNORM_PACK))
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
				out->decoder = LATTE_DEC_R5_G5_B5_A1_UNORM_SWAPPEDRB_TO_RGBA8;
				out->alternate = 1;
			}
			else
			{
				/* used in Super Mario 3D World for the hidden Luigi sprites */
				/* since order of channels is reversed in Vulkan compared to GX2 the format we need is A1B5G5R5 */
				out->vk_format = VK_FORMAT_A1R5G5B5_UNORM_PACK16;
				out->decoder = LATTE_DEC_R5_G5_B5_A1_UNORM_SWAPPEDRB;
				out->alternate = 1;
			}
			break;
		case LATTE_FMT_A1_B5_G5_R5_UNORM:
			if (!(caps & LATTE_CAP_A1R5G5B5_UNORM_PACK))
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
				out->decoder = LATTE_DEC_A1_B5_G5_R5_UNORM_VULKAN_TO_RGBA8;
				out->alternate = 1;
			}
			else
			{
				/* used by VC64 (e.g. Ocarina of Time) */
				out->vk_format = VK_FORMAT_A1R5G5B5_UNORM_PACK16; /* A 15 R 10..14, G 5..9 B 0..4 */
				out->decoder = LATTE_DEC_A1_B5_G5_R5_UNORM_VULKAN;
				out->alternate = 1;
			}
			break;
		case LATTE_FMT_R11_G11_B10_FLOAT:
			out->vk_format = VK_FORMAT_B10G11R11_UFLOAT_PACK32; /* verify if order of channels is still the same as GX2 */
			out->decoder = LATTE_DEC_R11_G11_B10_FLOAT;
			break;
		case LATTE_FMT_R4_G4_B4_A4_UNORM:
			if (!(caps & LATTE_CAP_R4G4B4A4_UNORM_PACK))
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
				out->decoder = LATTE_DEC_R4G4B4A4_UNORM_TO_RGBA8;
				out->alternate = 1;
			}
			else
			{
				out->vk_format = VK_FORMAT_R4G4B4A4_UNORM_PACK16;
				out->decoder = LATTE_DEC_R4_G4_B4_A4_UNORM;
				out->alternate = 1; /* channel order is different? */
			}
			break;
			/* special formats - R10G10B10_A2 */
		case LATTE_FMT_R10_G10_B10_A2_UNORM:
			out->vk_format = VK_FORMAT_A2B10G10R10_UNORM_PACK32; /* todo - verify */
			out->decoder = LATTE_DEC_R10_G10_B10_A2_UNORM;
			break;
		case LATTE_FMT_R10_G10_B10_A2_SNORM:
			out->vk_format = VK_FORMAT_R16G16B16A16_SNORM; /* Vulkan has VK_FORMAT_A2R10G10B10_SNORM_PACK32 but it doesnt work? */
			out->decoder = LATTE_DEC_R10_G10_B10_A2_SNORM_TO_RGBA16;
			out->alternate = 1;
			break;
		case LATTE_FMT_R10_G10_B10_A2_SRGB:
			out->vk_format = VK_FORMAT_A2B10G10R10_UNORM_PACK32; /* todo - verify */
			out->decoder = LATTE_DEC_R10_G10_B10_A2_UNORM;
			out->alternate = 1;
			break;
			/* compressed formats */
		case LATTE_FMT_BC1_SRGB:
			if ((caps & LATTE_CAP_BC1))
			{
				out->vk_format = VK_FORMAT_BC1_RGBA_SRGB_BLOCK; /* todo - verify */
				out->decoder = LATTE_DEC_BC1;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_SRGB;
				out->decoder = LATTE_DEC_BC1_RGBA8;
			}
			break;
		case LATTE_FMT_BC1_UNORM:
			if ((caps & LATTE_CAP_BC1))
			{
				out->vk_format = VK_FORMAT_BC1_RGBA_UNORM_BLOCK; /* todo - verify */
				out->decoder = LATTE_DEC_BC1;
			}
			else if ((caps & LATTE_CAP_NARROW_BC1) && (caps & LATTE_CAP_R5G5B5A1_UNORM_PACK))
			{
				/* Half the memory of RGBA8, with BC1's single bit of alpha kept */
				/* exactly and green reduced from six bits to five. Only on the */
				/* devices that have to decompress in the first place, and only */
				/* when asked for. */
				out->vk_format = VK_FORMAT_R5G5B5A1_UNORM_PACK16;
				out->decoder = LATTE_DEC_BC1_RGB5A1;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
				out->decoder = LATTE_DEC_BC1_RGBA8;
			}
			break;
		case LATTE_FMT_BC2_UNORM:
			if ((caps & LATTE_CAP_BC2))
			{
				out->vk_format = VK_FORMAT_BC2_UNORM_BLOCK; /* todo - verify */
				out->decoder = LATTE_DEC_BC2;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
				out->decoder = LATTE_DEC_BC2_RGBA8;
			}
			break;
		case LATTE_FMT_BC2_SRGB:
			if ((caps & LATTE_CAP_BC2))
			{
				out->vk_format = VK_FORMAT_BC2_SRGB_BLOCK; /* todo - verify */
				out->decoder = LATTE_DEC_BC2;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_SRGB;
				out->decoder = LATTE_DEC_BC2_RGBA8;
			}
			break;
		case LATTE_FMT_BC3_UNORM:
			if ((caps & LATTE_CAP_BC3))
			{
				out->vk_format = VK_FORMAT_BC3_UNORM_BLOCK;
				out->decoder = LATTE_DEC_BC3;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_UNORM;
				out->decoder = LATTE_DEC_BC3_RGBA8;
			}
			break;
		case LATTE_FMT_BC3_SRGB:
			if ((caps & LATTE_CAP_BC3))
			{
				out->vk_format = VK_FORMAT_BC3_SRGB_BLOCK;
				out->decoder = LATTE_DEC_BC3;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8B8A8_SRGB;
				out->decoder = LATTE_DEC_BC3_RGBA8;
			}
			break;
		case LATTE_FMT_BC4_UNORM:
			if ((caps & LATTE_CAP_BC4))
			{
				out->vk_format = VK_FORMAT_BC4_UNORM_BLOCK;
				out->decoder = LATTE_DEC_BC4;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8_UNORM;
				out->decoder = LATTE_DEC_BC4_R8;
			}
			break;
		case LATTE_FMT_BC4_SNORM:
			if ((caps & LATTE_CAP_BC4))
			{
				out->vk_format = VK_FORMAT_BC4_SNORM_BLOCK;
				out->decoder = LATTE_DEC_BC4;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8_UNORM;
				out->decoder = LATTE_DEC_BC4_R8;
			}
			break;
		case LATTE_FMT_BC5_UNORM:
			if ((caps & LATTE_CAP_BC5))
			{
				out->vk_format = VK_FORMAT_BC5_UNORM_BLOCK;
				out->decoder = LATTE_DEC_BC5;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8_UNORM;
				out->decoder = LATTE_DEC_BC5_RG8;
			}
			break;
		case LATTE_FMT_BC5_SNORM:
			if ((caps & LATTE_CAP_BC5))
			{
				out->vk_format = VK_FORMAT_BC5_SNORM_BLOCK;
				out->decoder = LATTE_DEC_BC5;
			}
			else
			{
				out->vk_format = VK_FORMAT_R8G8_UNORM;
				out->decoder = LATTE_DEC_BC5_RG8;
			}
			break;
		case LATTE_FMT_R24_X8_UNORM:
			out->vk_format = VK_FORMAT_R32_SFLOAT;
			out->decoder = LATTE_DEC_R24_X8;
			out->alternate = 1;
			break;
		case LATTE_FMT_X24_G8_UINT:
			/* used by Color Splash and Resident Evil */
			out->vk_format = VK_FORMAT_R8G8B8A8_UINT; /* todo - should we use ABGR format? */
			out->decoder = LATTE_DEC_X24_G8_UINT; /* todo - verify */
			out->alternate = 1;
			break;
		case LATTE_FMT_R32_X8_FLOAT:
			/* seen in Disney Infinity 3.0 */
			out->vk_format = VK_FORMAT_R32_SFLOAT;
			out->decoder = LATTE_DEC_NULLDATA64;
			out->alternate = 1;
			break;
		default:
			out->unsupported = 1;
		}
	}
}

uint32_t latte_format_comp_sel(uint32_t format, uint32_t sel)
{
	switch ((int)format)
	{
	case LATTE_FMT_R8_UNORM: /* R8 is replicated on all channels (while OpenGL would return 1.0 for BGA instead) */
	case LATTE_FMT_R8_SNORM: /* probably the same as _UNORM, but needs testing */
		if (sel >= 1 && sel <= 3)
			sel = 0;
		break;
	case LATTE_FMT_A1_B5_G5_R5_UNORM: /* order of components is reversed (RGBA -> ABGR) */
		if (sel <= 3)
			sel = 3 - sel;
		break;
	case LATTE_FMT_BC4_UNORM:
	case LATTE_FMT_BC4_SNORM:
		if (sel >= 1 && sel <= 3)
			sel = 0;
		break;
	case LATTE_FMT_BC5_UNORM:
	case LATTE_FMT_BC5_SNORM:
		/* RG maps to RG; alpha read as green (guessed) */
		if (sel == 3)
			sel = 1;
		break;
	case LATTE_FMT_A2_B10_G10_R10_UNORM:
		/* reverse components (Wii U: ABGR, host: RGBA); Resident Evil Revelations */
		if (sel <= 3)
			sel = 3 - sel;
		break;
	case LATTE_FMT_X24_G8_UINT:
		/* everything to alpha */
		if (sel <= 3)
			sel = 3;
		break;
	case LATTE_FMT_R4_G4_UNORM:
		/* red and green swapped */
		if (sel == 0)
			sel = 1;
		else if (sel == 1)
			sel = 0;
		break;
	default:
		break;
	}
	return sel;
}

uint32_t latte_format_swizzle(uint32_t format, uint32_t word4)
{
	return latte_format_comp_sel(format, (word4 >> 16) & 7)
		| (latte_format_comp_sel(format, (word4 >> 19) & 7) << 3)
		| (latte_format_comp_sel(format, (word4 >> 22) & 7) << 6)
		| (latte_format_comp_sel(format, (word4 >> 25) & 7) << 9);
}
