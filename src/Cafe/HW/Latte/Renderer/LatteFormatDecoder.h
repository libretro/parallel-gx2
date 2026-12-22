#pragma once

// The decoder latte_format_choose names (latte_format.h), as Cemu's instance
#include "Cafe/HW/Latte/Core/LatteTextureLoader.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"

inline TextureDecoder* LatteFormat_Decoder(uint8 id)
{
	switch (id)
	{
	case LATTE_DEC_A1_B5_G5_R5_UNORM_VULKAN: return TextureDecoder_A1_B5_G5_R5_UNORM_vulkan::getInstance();
	case LATTE_DEC_A1_B5_G5_R5_UNORM_VULKAN_TO_RGBA8: return TextureDecoder_A1_B5_G5_R5_UNORM_vulkan_To_RGBA8::getInstance();
	case LATTE_DEC_BC1: return TextureDecoder_BC1::getInstance();
	case LATTE_DEC_BC1_RGB5A1: return TextureDecoder_BC1_rgb5a1::getInstance();
	case LATTE_DEC_BC1_RGBA8: return TextureDecoder_BC1_rgba8::getInstance();
	case LATTE_DEC_BC2: return TextureDecoder_BC2::getInstance();
	case LATTE_DEC_BC2_RGBA8: return TextureDecoder_BC2_rgba8::getInstance();
	case LATTE_DEC_BC3: return TextureDecoder_BC3::getInstance();
	case LATTE_DEC_BC3_RGBA8: return TextureDecoder_BC3_rgba8::getInstance();
	case LATTE_DEC_BC4: return TextureDecoder_BC4::getInstance();
	case LATTE_DEC_BC4_R8: return TextureDecoder_BC4_r8::getInstance();
	case LATTE_DEC_BC5: return TextureDecoder_BC5::getInstance();
	case LATTE_DEC_BC5_RG8: return TextureDecoder_BC5_rg8::getInstance();
	case LATTE_DEC_D24_S8: return TextureDecoder_D24_S8::getInstance();
	case LATTE_DEC_D32_S8_UINT_X24: return TextureDecoder_D32_S8_UINT_X24::getInstance();
	case LATTE_DEC_NULLDATA64: return TextureDecoder_NullData64::getInstance();
	case LATTE_DEC_R10_G10_B10_A2_SNORM_TO_RGBA16: return TextureDecoder_R10_G10_B10_A2_SNORM_To_RGBA16::getInstance();
	case LATTE_DEC_R10_G10_B10_A2_UNORM: return TextureDecoder_R10_G10_B10_A2_UNORM::getInstance();
	case LATTE_DEC_R11_G11_B10_FLOAT: return TextureDecoder_R11_G11_B10_FLOAT::getInstance();
	case LATTE_DEC_R16_FLOAT: return TextureDecoder_R16_FLOAT::getInstance();
	case LATTE_DEC_R16_G16: return TextureDecoder_R16_G16::getInstance();
	case LATTE_DEC_R16_G16_B16_A16: return TextureDecoder_R16_G16_B16_A16::getInstance();
	case LATTE_DEC_R16_G16_B16_A16_FLOAT: return TextureDecoder_R16_G16_B16_A16_FLOAT::getInstance();
	case LATTE_DEC_R16_G16_B16_A16_UINT: return TextureDecoder_R16_G16_B16_A16_UINT::getInstance();
	case LATTE_DEC_R16_G16_FLOAT: return TextureDecoder_R16_G16_FLOAT::getInstance();
	case LATTE_DEC_R16_SNORM: return TextureDecoder_R16_SNORM::getInstance();
	case LATTE_DEC_R16_UINT: return TextureDecoder_R16_UINT::getInstance();
	case LATTE_DEC_R16_UNORM: return TextureDecoder_R16_UNORM::getInstance();
	case LATTE_DEC_R24_X8: return TextureDecoder_R24_X8::getInstance();
	case LATTE_DEC_R32_FLOAT: return TextureDecoder_R32_FLOAT::getInstance();
	case LATTE_DEC_R32_G32_B32_A32_FLOAT: return TextureDecoder_R32_G32_B32_A32_FLOAT::getInstance();
	case LATTE_DEC_R32_G32_B32_A32_UINT: return TextureDecoder_R32_G32_B32_A32_UINT::getInstance();
	case LATTE_DEC_R32_G32_FLOAT: return TextureDecoder_R32_G32_FLOAT::getInstance();
	case LATTE_DEC_R32_G32_UINT: return TextureDecoder_R32_G32_UINT::getInstance();
	case LATTE_DEC_R32_UINT: return TextureDecoder_R32_UINT::getInstance();
	case LATTE_DEC_R4G4B4A4_UNORM_TO_RGBA8: return TextureDecoder_R4G4B4A4_UNORM_To_RGBA8::getInstance();
	case LATTE_DEC_R4G4_UNORM_TO_RGBA8: return TextureDecoder_R4G4_UNORM_To_RGBA8::getInstance();
	case LATTE_DEC_R4_G4: return TextureDecoder_R4_G4::getInstance();
	case LATTE_DEC_R4_G4_B4_A4_UNORM: return TextureDecoder_R4_G4_B4_A4_UNORM::getInstance();
	case LATTE_DEC_R4_G4_UNORM_TO_ABGR4: return TextureDecoder_R4_G4_UNORM_To_ABGR4::getInstance();
	case LATTE_DEC_R5G6B5_UNORM_TO_RGBA8: return TextureDecoder_R5G6B5_UNORM_To_RGBA8::getInstance();
	case LATTE_DEC_R5_G5_B5_A1_UNORM_SWAPPEDRB: return TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB::getInstance();
	case LATTE_DEC_R5_G5_B5_A1_UNORM_SWAPPEDRB_TO_RGBA8: return TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB_To_RGBA8::getInstance();
	case LATTE_DEC_R5_G6_B5_SWAPPEDRB: return TextureDecoder_R5_G6_B5_swappedRB::getInstance();
	case LATTE_DEC_R8: return TextureDecoder_R8::getInstance();
	case LATTE_DEC_R8_G8: return TextureDecoder_R8_G8::getInstance();
	case LATTE_DEC_R8_G8_B8_A8: return TextureDecoder_R8_G8_B8_A8::getInstance();
	case LATTE_DEC_R8_UINT: return TextureDecoder_R8_UINT::getInstance();
	case LATTE_DEC_X24_G8_UINT: return TextureDecoder_X24_G8_UINT::getInstance();
	default: return nullptr;
	}
}
