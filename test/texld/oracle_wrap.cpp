// The old texture loader (oracle_loader.inc: its start, input, the copy
// loops of AddrLibFastDecode.h and the readback's loops) in namespace oracle
// over the core's precompiled header, guest memory a buffer of the test's,
// and calls into it for texld_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "oracle.h"

typedef texld_t LatteTextureLoaderCtx;

uint8* memory_base;

uint8* memory_getPointerFromPhysicalOffset(uint32 physicalOffset)
{
	return memory_base + physicalOffset;
}

namespace CafeSystem
{
	uint64 GetForegroundTitleId()
	{
		return 0;
	}
}

#undef cemuLog_logDebug
#define cemuLog_logDebug(...) do {} while (0)

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void debugBreakpoint() {}

#include "oracle_loader.inc"

	// the decoders that convert their texels, as LatteTextureLoader.h and
	// LatteTextureLoader.cpp had them (oracle_decoders.inc)
	class TextureDecoder
	{
	public:
		virtual ~TextureDecoder() {}
		virtual sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) = 0;
		virtual sint32 getTexelCountX(LatteTextureLoaderCtx* textureLoader) { return textureLoader->width; }
		virtual sint32 getTexelCountY(LatteTextureLoaderCtx* textureLoader) { return textureLoader->height; }
		virtual void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) = 0;
		virtual void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) = 0;
	};
	template<typename T>
	class SingletonClass {};
	inline void BC1_GetPixel(uint8*, sint32, sint32, uint8*) {}
	void decodeBC1Block(uint8* inputData, float* output4x4RGBA);
	void decodeBC2Block_UNORM(uint8* inputData, float* imageRGBA);
	void decodeBC3Block_UNORM(uint8* inputData, float* imageRGBA);
	void decodeBC4Block_UNORM(uint8* blockStorage, float* rOutput);
	void decodeBC5Block_UNORM(uint8* blockStorage, float* rgOutput);
	void decodeBC5Block_SNORM(uint8* blockStorage, float* rgOutput);

#include "oracle_decoders.inc"
}

void oracle_setup(uint8_t* memory)
{
	memory_base = memory;
}

void oracle_begin(texld_t* ld, uint32_t slice, uint32_t mip, uint32_t image, uint32_t mipAddr, uint32_t format, uint32_t dim,
	uint32_t width, uint32_t height, uint32_t depth, uint32_t levels, uint32_t pitch, uint32_t tileMode, uint32_t swizzle)
{
	oracle::LatteTextureLoader_begin(ld, slice, mip, image, mipAddr, (Latte::E_GX2SURFFMT)format, (Latte::E_DIM)dim, width, height, depth, levels, pitch, (Latte::E_HWTILEMODE)tileMode, swizzle);
}

uint8_t* oracle_get_input(texld_t* ld, int32_t x, int32_t y)
{
	return oracle::LatteTextureLoader_GetInput(ld, x, y);
}

template<bool enc, bool comp>
static void copy(texld_t* ld, uint8_t* data, uint32_t bytes)
{
	switch (bytes)
	{
	case 1: oracle::optimizedDecodeLoops<uint8, 1, enc, comp>(ld, data); break;
	case 2: oracle::optimizedDecodeLoops<uint16, 1, enc, comp>(ld, data); break;
	case 4: oracle::optimizedDecodeLoops<uint32, 1, enc, comp>(ld, data); break;
	case 8: oracle::optimizedDecodeLoops<uint64, 1, enc, comp>(ld, data); break;
	case 16: oracle::optimizedDecodeLoops<uint64, 2, enc, comp>(ld, data); break;
	}
}

void oracle_copy(texld_t* ld, uint8_t* data, uint32_t bytes, int compressed, int encode)
{
	if (encode)
		compressed ? copy<true, true>(ld, data, bytes) : copy<true, false>(ld, data, bytes);
	else
		compressed ? copy<false, true>(ld, data, bytes) : copy<false, false>(ld, data, bytes);
}

// as LatteTextureLoader.h has them
class uint16_R5_G5_B5_A1_swapRB
{
public:
	void operator=(const uint16_R5_G5_B5_A1_swapRB& v)
	{
		internalVal = ((v.internalVal >> 10) & (0x1F << 0)) | ((v.internalVal << 10) & (0x1F << 10)) | (v.internalVal & ((0x1F << 5) | 0x8000));
	}

	uint16 internalVal;
};

class uint16_R5_G5_B5_A1_swapOpenGL
{
public:
	void operator=(const uint16_R5_G5_B5_A1_swapOpenGL& v)
	{
		uint16 red = (v.internalVal >> 0) & 0x1F;
		uint16 green = (v.internalVal >> 5) & 0x1F;
		uint16 blue = (v.internalVal >> 10) & 0x1F;
		uint16 alpha = (v.internalVal >> 15) & 0x1;
		internalVal = (red << 11) | (green << 6) | (blue << 1) | alpha;
	}
	uint16 internalVal;
};

void oracle_copy_5551(texld_t* ld, uint8_t* data, int kind)
{
	if (kind == 0)
		oracle::optimizedDecodeLoops<uint16_R5_G5_B5_A1_swapRB, 1, false, false>(ld, data);
	else
		oracle::optimizedDecodeLoops<uint16_R5_G5_B5_A1_swapOpenGL, 1, false, false>(ld, data);
}

void oracle_readback(texld_t* ld, uint32_t format, uint32_t tileMode, uint8_t* linear, uint32_t pitch)
{
	oracle::oracle_readback_body(ld, (Latte::E_GX2SURFFMT)format, (Latte::E_HWTILEMODE)tileMode, linear, pitch);
}

// the decoder of a texdec kind (latte_texdec.h's order)
static oracle::TextureDecoder* decoder(int kind)
{
	using namespace oracle;
	static TextureDecoder* d[] = {
		new TextureDecoder_R24_X8, new TextureDecoder_NullData64, new TextureDecoder_R4_G4_UNORM_To_RGBA4,
		new TextureDecoder_R4_G4_UNORM_To_ABGR4, new TextureDecoder_R4G4_UNORM_To_RGBA8, new TextureDecoder_R4G4_UNORM_To_RG8,
		new TextureDecoder_R4_G4_B4_A4_UNORM, new TextureDecoder_R4G4B4A4_UNORM_To_RGBA8, new TextureDecoder_R5_G6_B5_swappedRB,
		new TextureDecoder_R5G6B5_UNORM_To_RGBA8, new TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB_To_RGBA8,
		new TextureDecoder_A1_B5_G5_R5_UNORM_vulkan, new TextureDecoder_A1_B5_G5_R5_UNORM_vulkan_To_RGBA8,
		new TextureDecoder_BC1_UNORM_uncompress, new TextureDecoder_BC2_UNORM_uncompress, new TextureDecoder_BC3_UNORM_uncompress,
		new TextureDecoder_BC4_UNORM_uncompress, new TextureDecoder_BC5_UNORM_uncompress, new TextureDecoder_BC5_SNORM_uncompress,
		new TextureDecoder_BC1_rgba8, new TextureDecoder_BC2_rgba8, new TextureDecoder_BC3_rgba8, new TextureDecoder_BC1_rgb5a1,
		new TextureDecoder_BC4_r8, new TextureDecoder_BC5_rg8 };
	return d[kind];
}

uint32_t oracle_decoded_bytes(int kind, texld_t* ld)
{
	return (uint32_t)decoder(kind)->getBytesPerTexel(ld);
}

void oracle_decode(int kind, texld_t* ld, uint8_t* out)
{
	decoder(kind)->decode(ld, out);
}

// the other decoders of the zero kinds
void oracle_decode_zero(int which, texld_t* ld, uint8_t* out)
{
	using namespace oracle;
	static TextureDecoder* d[] = { new TextureDecoder_X24_G8_UINT, new TextureDecoder_NullData32,
		new TextureDecoder_R10_G10_B10_A2_SNORM_To_RGBA16, new TextureDecoder_A2_B10_G10_R10_UNORM_To_RGBA16 };
	d[which]->decode(ld, out);
}

void oracle_block(int which, const uint8_t* in, float* out)
{
	uint8* b = (uint8*)in;
	switch (which)
	{
	case 0: oracle::decodeBC1Block(b, out); break;
	case 1: oracle::decodeBC2Block_UNORM(b, out); break;
	case 2: oracle::decodeBC3Block_UNORM(b, out); break;
	case 3: oracle::decodeBC4Block_UNORM(b, out); break;
	case 4: oracle::decodeBC5Block_UNORM(b, out); break;
	default: oracle::decodeBC5Block_SNORM(b, out); break;
	}
}

uint16_t oracle_pack5551(uint32_t rgba)
{
	return oracle::_bcPack5551(rgba);
}
