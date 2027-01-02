#pragma once
#include "util/helpers/ClassWrapper.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "util/ImageWriter/tga.h"

// the loader's walk over a level is latte_texld.c
#include "Cafe/HW/Latte/Core/latte_texld.h"

typedef texld_t LatteTextureLoaderCtx;
static_assert(sizeof(Latte::E_HWTILEMODE) == 4 && sizeof(bool) == 1);

uint8* LatteTextureLoader_GetInput(LatteTextureLoaderCtx* textureLoader, sint32 x, sint32 y);

#include "Cafe/HW/Latte/LatteAddrLib/AddrLibFastDecode.h"

// the decoders that convert their texels, and the BC blocks, are latte_texdec.c
#include "Cafe/HW/Latte/Core/latte_texdec.h"

inline void BC1_GetPixel(uint8* inputData, sint32 x, sint32 y, uint8 rgba[4])
{
	// read colors
	uint16 c0 = *(uint16*)(inputData + 0);
	uint16 c1 = *(uint16*)(inputData + 2);
	// decode colors (RGB565 -> RGB888)
	float r[4];
	float g[4];
	float b[4];
	float a[4];
	b[0] = (float)((c0 >> 0) & 0x1F) / 31.0f;
	b[1] = (float)((c1 >> 0) & 0x1F) / 31.0f;
	g[0] = (float)((c0 >> 5) & 0x3F) / 63.0f;
	g[1] = (float)((c1 >> 5) & 0x3F) / 63.0f;
	r[0] = (float)((c0 >> 11) & 0x1F) / 31.0f;
	r[1] = (float)((c1 >> 11) & 0x1F) / 31.0f;
	a[0] = 1.0f;
	a[1] = 1.0f;
	a[2] = 1.0f;

	if (c0 > c1)
	{
		r[2] = (r[0] * 2.0f + r[1]) / 3.0f;
		r[3] = (r[0] * 1.0f + r[1] * 2.0f) / 3.0f;
		g[2] = (g[0] * 2.0f + g[1]) / 3.0f;
		g[3] = (g[0] * 1.0f + g[1] * 2.0f) / 3.0f;
		b[2] = (b[0] * 2.0f + b[1]) / 3.0f;
		b[3] = (b[0] * 1.0f + b[1] * 2.0f) / 3.0f;
		a[3] = 1.0f;
	}
	else
	{
		r[2] = (r[0] + r[1]) / 2.0f;
		r[3] = 0.0f;
		g[2] = (g[0] + g[1]) / 2.0f;
		g[3] = 0.0f;
		b[2] = (b[0] + b[1]) / 2.0f;
		b[3] = 0.0f;
		a[3] = 0.0f;
	}

	uint8* indexData = inputData + 4;

	uint8 i = (indexData[y] >> (x * 2)) & 3;
	rgba[0] = (uint8)(r[i] * 255.0f);
	rgba[1] = (uint8)(g[i] * 255.0f);
	rgba[2] = (uint8)(b[i] * 255.0f);
	rgba[3] = (uint8)(a[i] * 255.0f);
}

// decodes a specific GPU7 texture format into a native linear format that can be used by the render API
class TextureDecoder
{
public:
	// properties
	virtual sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) = 0;
	virtual sint32 getTexelCountX(LatteTextureLoaderCtx* textureLoader)
	{
		return textureLoader->width;
	}

	virtual sint32 getTexelCountY(LatteTextureLoaderCtx* textureLoader)
	{
		return textureLoader->height;
	}

	// image size
	virtual sint32 calculateImageSize(LatteTextureLoaderCtx* textureLoader)
	{
		return getTexelCountX(textureLoader) * getTexelCountY(textureLoader) * getBytesPerTexel(textureLoader);
	}

	// decode loop
	virtual void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) = 0;

	virtual void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) = 0;
};

class TextureDecoder_R16_G16_B16_A16_FLOAT : public TextureDecoder, public SingletonClass<TextureDecoder_R16_G16_B16_A16_FLOAT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo: dump 16 bit float formats properly
		float r16f = (float)(*((uint16*)blockData + 0));
		float g16f = (float)(*((uint16*)blockData + 1));
		float b16f = (float)(*((uint16*)blockData + 2));
		float a16f = (float)(*((uint16*)blockData + 3));
		*(outputPixel + 0) = (uint8)(r16f * 255.0f);
		*(outputPixel + 1) = (uint8)(g16f * 255.0f);
		*(outputPixel + 2) = (uint8)(b16f * 255.0f);
		*(outputPixel + 3) = (uint8)(a16f * 255.0f);
	}
};

class TextureDecoder_R16_G16_FLOAT : public TextureDecoder, public SingletonClass<TextureDecoder_R16_G16_FLOAT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo: dump 16 bit float formats properly
		float r16f = (float)(*((uint16*)blockData + 0));
		float g16f = (float)(*((uint16*)blockData + 1));
		*(outputPixel + 0) = (uint8)(r16f * 255.0f);
		*(outputPixel + 1) = (uint8)(g16f * 255.0f);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R16_SNORM : public TextureDecoder, public SingletonClass<TextureDecoder_R16_SNORM>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint16*)blockData) + 0) >> 8) / 2 + 128;
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R16_FLOAT : public TextureDecoder, public SingletonClass<TextureDecoder_R16_FLOAT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo: dump 16 bit float formats properly
		float r16f = (float)(*((uint16*)blockData + 0));
		*(outputPixel + 0) = (uint8)(r16f * 255.0f);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R32_FLOAT : public TextureDecoder, public SingletonClass<TextureDecoder_R32_FLOAT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float r32f = *((float*)blockData + 0);
		*(outputPixel + 0) = (uint8)(r32f * 255.0f);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R32_G32_FLOAT : public TextureDecoder, public SingletonClass<TextureDecoder_R32_G32_FLOAT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float r32f = *((float*)blockData + 0);
		float g32f = *((float*)blockData + 1);
		*(outputPixel + 0) = (uint8)(r32f * 255.0f);
		*(outputPixel + 1) = (uint8)(g32f * 255.0f);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R32_G32_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_R32_G32_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint32*)blockData) + 0) >> 24);
		*(outputPixel + 1) = (uint8)(*(((uint32*)blockData) + 1) >> 24);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};


class TextureDecoder_R32_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_R32_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint32*)blockData) + 0) >> 24);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R16_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_R16_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint16*)blockData) + 0) >> 8);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R8_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_R8_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint8, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = *(blockData + 0);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R32_G32_B32_A32_FLOAT : public TextureDecoder, public SingletonClass<TextureDecoder_R32_G32_B32_A32_FLOAT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 2, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float r32f = *((float*)blockData + 0);
		float g32f = *((float*)blockData + 1);
		float b32f = *((float*)blockData + 2);
		float a32f = *((float*)blockData + 3);
		*(outputPixel + 0) = (uint8)(r32f * 255.0f);
		*(outputPixel + 1) = (uint8)(g32f * 255.0f);
		*(outputPixel + 2) = (uint8)(b32f * 255.0f);
		*(outputPixel + 3) = (uint8)(a32f * 255.0f);
	}
};

class TextureDecoder_R32_G32_B32_A32_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_R32_G32_B32_A32_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 2, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint32*)blockData) + 0) >> 24);
		*(outputPixel + 1) = (uint8)(*(((uint32*)blockData) + 1) >> 24);
		*(outputPixel + 2) = (uint8)(*(((uint32*)blockData) + 2) >> 24);
		*(outputPixel + 3) = (uint8)(*(((uint32*)blockData) + 3) >> 24);
	}
};

class TextureDecoder_R16_G16_B16_A16_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_R16_G16_B16_A16_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint16*)blockData) + 0) >> 8);
		*(outputPixel + 1) = (uint8)(*(((uint16*)blockData) + 1) >> 8);
		*(outputPixel + 2) = (uint8)(*(((uint16*)blockData) + 2) >> 8);
		*(outputPixel + 3) = (uint8)(*(((uint16*)blockData) + 3) >> 8);
	}
};


class TextureDecoder_R8_G8_B8_A8_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_R8_G8_B8_A8_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 1;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = *(blockData + 0);
		*(outputPixel + 1) = *(blockData + 1);
		*(outputPixel + 2) = *(blockData + 2);
		*(outputPixel + 3) = *(blockData + 3);
	}
};

class TextureDecoder_R24_X8 : public TextureDecoder, public SingletonClass<TextureDecoder_R24_X8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_ZERO32, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_X24_G8_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_X24_G8_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_ZERO32, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_D32_S8_UINT_X24 : public TextureDecoder, public SingletonClass<TextureDecoder_D32_S8_UINT_X24>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 8;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_R4_G4_UNORM_To_RGBA4 : public TextureDecoder, public SingletonClass<TextureDecoder_R4_G4_UNORM_To_RGBA4>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R4G4_TO_RGBA4, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 c0 = (v0 & 0xF);
		uint8 c1 = (v0 >> 4) & 0xF;
		c0 = (c0 << 4) | c0;
		c1 = (c1 << 4) | c1;
		*(outputPixel + 0) = c0;
		*(outputPixel + 1) = c1;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4_G4_UNORM_To_ABGR4 : public TextureDecoder, public SingletonClass<TextureDecoder_R4_G4_UNORM_To_ABGR4>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R4G4_TO_ABGR4, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 c0 = (v0 & 0xF);
		uint8 c1 = (v0 >> 4) & 0xF;
		c0 = (c0 << 4) | c0;
		c1 = (c1 << 4) | c1;
		*(outputPixel + 0) = c0;
		*(outputPixel + 1) = c1;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4G4_UNORM_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R4G4_UNORM_To_RGBA8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R4G4_TO_RGBA8, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 red4 = (v0 >> 4) & 0xF;
		uint8 green4 = (v0 & 0xF);
		red4 = (red4 << 4) | red4;
		green4 = (green4 << 4) | green4;
		*(outputPixel + 0) = red4;
		*(outputPixel + 1) = green4;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4G4_UNORM_To_RG8 : public TextureDecoder, public SingletonClass<TextureDecoder_R4G4_UNORM_To_RG8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R4G4_TO_RG8, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 red4 = (v0 >> 4) & 0xF;
		uint8 green4 = (v0 & 0xF);
		red4 = (red4 << 4) | red4;
		green4 = (green4 << 4) | green4;
		*(outputPixel + 0) = red4;
		*(outputPixel + 1) = green4;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4_G4_B4_A4_UNORM : public TextureDecoder, public SingletonClass<TextureDecoder_R4_G4_B4_A4_UNORM>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R4G4B4A4, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 v1 = *(blockData + 1);
		uint8 c0 = (v0 & 0xF);
		uint8 c1 = (v0 >> 4) & 0xF;
		uint8 c2 = (v1 & 0xF);
		uint8 c3 = (v1 >> 4) & 0xF;
		c0 = (c0 << 4) | c0;
		c1 = (c1 << 4) | c1;
		c2 = (c2 << 4) | c2;
		c3 = (c3 << 4) | c3;
		*(outputPixel + 0) = c0;
		*(outputPixel + 1) = c1;
		*(outputPixel + 2) = c2;
		*(outputPixel + 3) = c3;
	}
};

class TextureDecoder_R4G4B4A4_UNORM_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R4G4B4A4_UNORM_To_RGBA8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R4G4B4A4_TO_RGBA8, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 v1 = *(blockData + 1);

		uint8 red4 = (v0 & 0xF);
		uint8 green4 = (v0 >> 4) & 0xF;
		uint8 blue4 = (v1) & 0xF;
		uint8 alpha4 = (v1 >> 4) & 0xF;

		red4 = (red4 << 4) | red4;
		green4 = (green4 << 4) | green4;
		blue4 = (blue4 << 4) | blue4;
		alpha4 = (alpha4 << 4) | alpha4;

		*(outputPixel + 0) = red4;
		*(outputPixel + 1) = green4;
		*(outputPixel + 2) = blue4;
		*(outputPixel + 3) = alpha4;
	}
};

class TextureDecoder_R8_G8_B8_A8 : public TextureDecoder, public SingletonClass<TextureDecoder_R8_G8_B8_A8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = *(blockData + 0);
		*(outputPixel + 1) = *(blockData + 1);
		*(outputPixel + 2) = *(blockData + 2);
		*(outputPixel + 3) = *(blockData + 3);
	}
};

class TextureDecoder_D24_S8 : public TextureDecoder, public SingletonClass<TextureDecoder_D24_S8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint32 d24 = (*(uint32*)blockData) & 0xFFFFFF;
		uint8 s8 = (*(uint32*)blockData >> 24) & 0xFF;
		*(outputPixel + 0) = (uint8)(d24 >> 16);
		*(outputPixel + 1) = (uint8)(d24 >> 16);
		*(outputPixel + 2) = (uint8)(d24 >> 16);
		*(outputPixel + 3) = s8;
	}
};

class TextureDecoder_NullData32 : public TextureDecoder, public SingletonClass<TextureDecoder_NullData32>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_ZERO32, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_NullData64 : public TextureDecoder, public SingletonClass<TextureDecoder_NullData64>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 8;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_ZERO64, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_R8 : public TextureDecoder, public SingletonClass<TextureDecoder_R8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint8, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = *(blockData + 0);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R8_G8 : public TextureDecoder, public SingletonClass<TextureDecoder_R8_G8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = *(blockData + 0);
		*(outputPixel + 1) = *(blockData + 1);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4_G4 : public TextureDecoder, public SingletonClass<TextureDecoder_R4_G4>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint8, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = (*(uint8*)(blockData + 0));
		uint8 c0 = (v0 & 0xF);
		uint8 c1 = (v0 >> 4) & 0xF;
		c0 = (c0 << 4) | c0;
		c1 = (c1 << 4) | c1;
		*(outputPixel + 0) = c0;
		*(outputPixel + 1) = c1;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R16_UNORM : public TextureDecoder, public SingletonClass<TextureDecoder_R16_UNORM>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint16*)blockData) + 0) >> 8);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R16_G16_B16_A16 : public TextureDecoder, public SingletonClass<TextureDecoder_R16_G16_B16_A16>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint16*)blockData) + 0) >> 8);
		*(outputPixel + 1) = (uint8)(*(((uint16*)blockData) + 1) >> 8);
		*(outputPixel + 2) = (uint8)(*(((uint16*)blockData) + 2) >> 8);
		*(outputPixel + 3) = (uint8)(*(((uint16*)blockData) + 3) >> 8);
	}
};

class TextureDecoder_R16_G16 : public TextureDecoder, public SingletonClass<TextureDecoder_R16_G16>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		*(outputPixel + 0) = (uint8)(*(((uint16*)blockData) + 0) >> 8);
		*(outputPixel + 1) = (uint8)(*(((uint16*)blockData) + 1) >> 8);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R5_G6_B5 : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G6_B5>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 0) & 0x1F;
		uint8 green6 = (colorData >> 5) & 0x3F;
		uint8 blue5 = (colorData >> 11) & 0x1F;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green6 << 2) | (green6 >> 4);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R5_G6_B5_swappedRB : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G6_B5_swappedRB>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R5G6B5_SWAP_RB, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 0) & 0x1F;
		uint8 green6 = (colorData >> 5) & 0x3F;
		uint8 blue5 = (colorData >> 11) & 0x1F;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green6 << 2) | (green6 >> 4);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R5G6B5_UNORM_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R5G6B5_UNORM_To_RGBA8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_R5G6B5_TO_RGBA8, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 v0 = *(uint16*)(blockData + 0);
		uint8 c0 = (v0 & 0x1F);// red
		uint8 c1 = (v0 >> 5) & 0x3F;// green
		uint8 c2 = (v0 >> 11) & 0x1F; // blue
		c0 = (c0 << 3) | c0 >> 3;
		c1 = (c1 << 2) | c1 >> 4;
		c2 = (c2 << 3) | c2 >> 3;
		*(outputPixel + 0) = c0;// red
		*(outputPixel + 1) = c1;// green
		*(outputPixel + 2) = c2;// blue
		*(outputPixel + 3) = 255;// alpha
	}
};

class TextureDecoder_R5_G5_B5_A1_UNORM : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G5_B5_A1_UNORM>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 0) & 0x1F;
		uint8 green5 = (colorData >> 5) & 0x1F;
		uint8 blue5 = (colorData >> 10) & 0x1F;
		uint8 alpha1 = (colorData >> 11) & 0x1;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = (alpha1 << 3);
	}
};

class uint16_R5_G5_B5_A1_swapRB
{
public:
	void operator=(const uint16_R5_G5_B5_A1_swapRB& v)
	{
		internalVal = ((v.internalVal >> 10) & (0x1F << 0)) | ((v.internalVal << 10) & (0x1F << 10)) | (v.internalVal & ((0x1F << 5) | 0x8000));
	}

	uint16 internalVal;
};

static_assert(sizeof(uint16_R5_G5_B5_A1_swapRB) == 2);

class TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		// the texels copied as they are, then their red and blue swapped
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
		texld_convert_5551(textureLoader, outputData, TEXLD_5551_SWAP_RB);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 0) & 0x1F;
		uint8 green5 = (colorData >> 5) & 0x1F;
		uint8 blue5 = (colorData >> 10) & 0x1F;
		uint8 alpha1 = (colorData >> 11) & 0x1;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = (alpha1 << 3);
	}
};

class TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB_To_RGBA8>
{
public:
//2656
    sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
    {
        return 4;
    }

    void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
    {
        texdec_decode(TEXDEC_R5G5B5A1_SWAP_RB_TO_RGBA8, textureLoader, outputData);
    }

    void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
    {
        uint16 colorData = (*(uint16*)blockData);
        uint8 red = (colorData >> 0) & 0x1F;
        uint8 green = (colorData >> 5) & 0x1F;
        uint8 blue = (colorData >> 10) & 0x1F;
        uint8 alpha = (colorData >> 15) & 0x1;
        *(outputPixel + 0) = (red << 3) | (red >> 2);
        *(outputPixel + 1) = (green << 3) | (green >> 2);
        *(outputPixel + 2) = (blue << 3) | (blue >> 2);
        *(outputPixel + 3) = alpha * 0xff;
    }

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

static_assert(sizeof(uint16_R5_G5_B5_A1_swapOpenGL) == 2);

class TextureDecoder_R5_G5_B5_A1_UNORM_swappedOpenGL : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G5_B5_A1_UNORM_swappedOpenGL>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		// the texels copied as they are, then laid out as R5G5B5A1
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
		texld_convert_5551(textureLoader, outputData, TEXLD_5551_OPENGL);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 0) & 0x1F;
		uint8 green5 = (colorData >> 5) & 0x1F;
		uint8 blue5 = (colorData >> 10) & 0x1F;
		uint8 alpha1 = (colorData >> 11) & 0x1;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = (alpha1 << 3);
	}
};

class TextureDecoder_A1_B5_G5_R5_UNORM : public TextureDecoder, public SingletonClass<TextureDecoder_A1_B5_G5_R5_UNORM>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint16, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 11) & 0x1F;
		uint8 green5 = (colorData >> 6) & 0x1F;
		uint8 blue5 = (colorData >> 1) & 0x1F;
		uint8 alpha1 = (colorData >> 0) & 0x1;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = (alpha1 << 3);
	}
};

class TextureDecoder_A1_B5_G5_R5_UNORM_vulkan : public TextureDecoder, public SingletonClass<TextureDecoder_A1_B5_G5_R5_UNORM_vulkan>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_A1B5G5R5_VULKAN, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 11) & 0x1F;
		uint8 green5 = (colorData >> 6) & 0x1F;
		uint8 blue5 = (colorData >> 1) & 0x1F;
		uint8 alpha1 = (colorData >> 0) & 0x1;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = (alpha1 << 3);
	}
};

class TextureDecoder_A1_B5_G5_R5_UNORM_vulkan_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_A1_B5_G5_R5_UNORM_vulkan_To_RGBA8>
{
public:
    sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
    {
        return 4;
    }

    void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
    {
        texdec_decode(TEXDEC_A1B5G5R5_VULKAN_TO_RGBA8, textureLoader, outputData);
    }

    void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
    {
        uint16 colorData = (*(uint16*)blockData);
        uint8 red5 = (colorData >> 11) & 0x1F;
        uint8 green5 = (colorData >> 6) & 0x1F;
        uint8 blue5 = (colorData >> 1) & 0x1F;
        uint8 alpha1 = (colorData >> 0) & 0x1;
        *(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
        *(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
        *(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
        *(outputPixel + 3) = (alpha1 << 3);
    }
};


class TextureDecoder_R10_G10_B10_A2_UNORM : public TextureDecoder, public SingletonClass<TextureDecoder_R10_G10_B10_A2_UNORM>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 r10 = ((*(uint32*)blockData) >> 0) & 0x3FF;
		uint16 g10 = ((*(uint32*)blockData) >> 10) & 0x3FF;
		uint16 b10 = ((*(uint32*)blockData) >> 20) & 0x3FF;
		uint8 a2 = ((*(uint32*)blockData) >> 30) & 0x3;
		*(outputPixel + 0) = (uint8)(r10 >> 6);
		*(outputPixel + 1) = (uint8)(g10 >> 6);
		*(outputPixel + 2) = (uint8)(b10 >> 6);
		*(outputPixel + 3) = a2;
	}
};

class TextureDecoder_R10_G10_B10_A2_SNORM_To_RGBA16 : public TextureDecoder, public SingletonClass<TextureDecoder_R10_G10_B10_A2_SNORM_To_RGBA16>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_ZERO64, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 r10 = ((*(uint32*)blockData) >> 0) & 0x3FF;
		uint16 g10 = ((*(uint32*)blockData) >> 10) & 0x3FF;
		uint16 b10 = ((*(uint32*)blockData) >> 20) & 0x3FF;
		uint8 a2 = ((*(uint32*)blockData) >> 30) & 0x3;
		*(outputPixel + 0) = (uint8)(r10 >> 6) / 2 + 128;
		*(outputPixel + 1) = (uint8)(g10 >> 6) / 2 + 128;
		*(outputPixel + 2) = (uint8)(b10 >> 6) / 2 + 128;
		*(outputPixel + 3) = a2 / 2 + 128;
	}
};

class TextureDecoder_A2_B10_G10_R10_UNORM_To_RGBA16 : public TextureDecoder, public SingletonClass<TextureDecoder_A2_B10_G10_R10_UNORM_To_RGBA16>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_ZERO64, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 a2 = ((*(uint32*)blockData) >> 0) & 0x3;
		uint16 r10 = ((*(uint32*)blockData) >> 2) & 0x3FF;
		uint16 g10 = ((*(uint32*)blockData) >> 12) & 0x3FF;
		uint16 b10 = ((*(uint32*)blockData) >> 22) & 0x3FF;
		*(outputPixel + 0) = (uint8)(r10 >> 6);
		*(outputPixel + 1) = (uint8)(g10 >> 6);
		*(outputPixel + 2) = (uint8)(b10 >> 6);
		*(outputPixel + 3) = a2;
	}
};

class TextureDecoder_R11_G11_B10_FLOAT : public TextureDecoder, public SingletonClass<TextureDecoder_R11_G11_B10_FLOAT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint32, 1, false, false>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo: add dumping support
	}
};

class TextureDecoder_BC1_UNORM_uncompress_generic : public TextureDecoder
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC1_FLOAT, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		BC1_GetPixel(blockData, blockOffsetX, blockOffsetY, outputPixel);
	}
};

class TextureDecoder_BC1_UNORM_uncompress : public TextureDecoder_BC1_UNORM_uncompress_generic, public SingletonClass<TextureDecoder_BC1_UNORM_uncompress>
{
	// reuse TextureDecoder_BC1_UNORM_uncompress_generic
};

class TextureDecoder_BC1_SRGB_uncompress : public TextureDecoder_BC1_UNORM_uncompress_generic, public SingletonClass<TextureDecoder_BC1_SRGB_uncompress>
{
	// reuse TextureDecoder_BC1_UNORM_uncompress_generic
};

class TextureDecoder_BC1 : public TextureDecoder, public SingletonClass<TextureDecoder_BC1>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 8;
	}

	sint32 getTexelCountX(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->width + 3) / 4;
	}

	sint32 getTexelCountY(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->height + 3) / 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, true>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		BC1_GetPixel(blockData, blockOffsetX, blockOffsetY, outputPixel);
	}
};

class TextureDecoder_BC2 : public TextureDecoder, public SingletonClass<TextureDecoder_BC2>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	sint32 getTexelCountX(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->width + 3) / 4;
	}

	sint32 getTexelCountY(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->height + 3) / 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 2, false, true>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgbaBlock[4 * 4 * 4];
		texdec_bc2_float(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC2_UNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC2_UNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC2_FLOAT, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgbaBlock[4 * 4 * 4];
		texdec_bc2_float(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC2_SRGB_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC2_SRGB_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC2_FLOAT, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo - apply srgb conversion
		float rgbaBlock[4 * 4 * 4];
		texdec_bc2_float(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC3_uncompress_generic : public TextureDecoder
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC3_FLOAT, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgbaBlock[4 * 4 * 4];
		texdec_bc3_float(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC3_UNORM_uncompress : public TextureDecoder_BC3_uncompress_generic, public SingletonClass<TextureDecoder_BC3_UNORM_uncompress>
{
	// reuse TextureDecoder_BC3_uncompress_generic
};

class TextureDecoder_BC3_SRGB_uncompress : public TextureDecoder_BC3_uncompress_generic, public SingletonClass<TextureDecoder_BC3_SRGB_uncompress>
{
	// reuse TextureDecoder_BC3_uncompress_generic
};

class TextureDecoder_BC3 : public TextureDecoder, public SingletonClass<TextureDecoder_BC3>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 16;
	}

	sint32 getTexelCountX(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->width + 3) / 4;
	}

	sint32 getTexelCountY(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->height + 3) / 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 2, false, true>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgbaBlock[4 * 4 * 4];
		texdec_bc3_float(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC4_UNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC4_UNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC4_FLOAT, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rBlock[4 * 4 * 1];
		texdec_bc4_float(blockData, rBlock);
		float red = rBlock[(blockOffsetX + blockOffsetY * 4) * 1 + 0];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_BC4 : public TextureDecoder, public SingletonClass<TextureDecoder_BC4>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 8;
	}

	sint32 getTexelCountX(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->width + 3) / 4;
	}

	sint32 getTexelCountY(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->height + 3) / 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 1, false, true>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rBlock[4 * 4 * 1];
		texdec_bc4_float(blockData, rBlock);
		float red = rBlock[(blockOffsetX + blockOffsetY * 4) * 1 + 0];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_BC5_UNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC5_UNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC5_FLOAT, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgBlock[4 * 4 * 2];
		texdec_bc5_float(blockData, rgBlock);
		float red = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 0];
		float green = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 1];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_BC5_SNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC5_SNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC5_SNORM_FLOAT, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo: fix BC5 SNORM dumping
		float rgBlock[4 * 4 * 2];
		texdec_bc5_snorm_float(blockData, rgBlock);
		float red = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 0];
		float green = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 1];
		*(outputPixel + 0) = (uint8)((0.5f + red * 0.5f) * 255.0f);
		*(outputPixel + 1) = (uint8)((0.5f + green * 0.5f) * 255.0f);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

/*
** BC decoded to 8 bits per channel, for devices whose Vulkan driver reports no
** support for the BC formats at all - every Mali one, among others. The
** _uncompress decoders above answer the same need but hand back floats, which
** costs 16 bytes per texel where BC1 costs half a byte; that is fine on a
** desktop with memory to spare and hopeless on a phone. These keep the same
** block layouts and write the 8-bit values the texture actually held.
**
** The arithmetic is integer rather than float, which matters because on such a
** device this runs for every BC texture the title uploads. The old route built
** sixteen RGBA floats per block and then converted each of the sixty-four back
** to a byte; here the block's four (or eight) distinct values are widened once
** and the pixels are copies of them. Measured on an aarch64 phone-class core
** that is a little over three times faster for BC1.
**
** Nothing about the result changes: BC_MIX (latte_texdec.c) is the same rounding the
** float path did, done in one step instead of two, and every endpoint pair a
** block can hold has been checked to produce the identical byte.
**
** Decoding is per block rather than per pixel because decodePixelToRGBA would
** decode the whole 4x4 again for each of its sixteen pixels.
*/
// Shared by BC1, BC2 and BC3: all three decode to RGBA and differ only in how
// the block is unpacked.
template<int TKind>
class TextureDecoder_BCn_rgba8 : public TextureDecoder
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TKind, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint32 rgbaBlock[4 * 4];
		if constexpr (TKind == TEXDEC_BC1_RGBA8)
			texdec_bc1_rgba8(blockData, rgbaBlock);
		else if constexpr (TKind == TEXDEC_BC2_RGBA8)
			texdec_bc2_rgba8(blockData, rgbaBlock);
		else
			texdec_bc3_rgba8(blockData, rgbaBlock);
		memcpy(outputPixel, rgbaBlock + (blockOffsetX + blockOffsetY * 4), sizeof(uint32));
	}
};

class TextureDecoder_BC1_rgba8 : public TextureDecoder_BCn_rgba8<TEXDEC_BC1_RGBA8>, public SingletonClass<TextureDecoder_BC1_rgba8> {};

/*
** BC1 decoded to 16 bits per texel instead of 32, for devices that have to
** decompress it. BC1 is half a byte per texel, so RGBA8 is an eight-fold
** expansion - on Deus Ex that is 137 MB of a 211 MB working set, the single
** largest item there, on hardware with 4 GB in total.
**
** R5G5B5A1 halves it. The alpha is exact: BC1 carries one bit of it, and so
** does this. The colour is not - green goes from six bits to five, and the
** interpolated entries are rounded once more than before - so this is a
** trade, and it lives behind an option rather than being the default.
**
** SRGB is deliberately not narrowed: Vulkan has no SRGB variant of a 5551
** packed format, and silently treating one as UNORM would change more than
** the precision.
*/
class TextureDecoder_BC1_rgb5a1 : public TextureDecoder, public SingletonClass<TextureDecoder_BC1_rgb5a1>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC1_RGB5A1, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint32 rgbaBlock[4 * 4];
		texdec_bc1_rgba8(blockData, rgbaBlock);
		memcpy(outputPixel, rgbaBlock + (blockOffsetX + blockOffsetY * 4), sizeof(uint32));
	}
};
class TextureDecoder_BC2_rgba8 : public TextureDecoder_BCn_rgba8<TEXDEC_BC2_RGBA8>, public SingletonClass<TextureDecoder_BC2_rgba8> {};
class TextureDecoder_BC3_rgba8 : public TextureDecoder_BCn_rgba8<TEXDEC_BC3_RGBA8>, public SingletonClass<TextureDecoder_BC3_rgba8> {};

// BC4 holds one channel and BC5 two, so they go to R8 and RG8 rather than
// padding out to RGBA and paying four bytes a texel for it.
class TextureDecoder_BC4_r8 : public TextureDecoder, public SingletonClass<TextureDecoder_BC4_r8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC4_R8, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 rBlock[4 * 4];
		texdec_bc4_r8(blockData, rBlock);
		outputPixel[0] = rBlock[blockOffsetX + blockOffsetY * 4];
		outputPixel[1] = 0;
		outputPixel[2] = 0;
		outputPixel[3] = 255;
	}
};

class TextureDecoder_BC5_rg8 : public TextureDecoder, public SingletonClass<TextureDecoder_BC5_rg8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		texdec_decode(TEXDEC_BC5_RG8, textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 rgBlock[4 * 4 * 2];
		texdec_bc5_rg8(blockData, rgBlock);
		const uint8* pixel = rgBlock + (blockOffsetX + blockOffsetY * 4) * 2;
		outputPixel[0] = pixel[0];
		outputPixel[1] = pixel[1];
		outputPixel[2] = 0;
		outputPixel[3] = 255;
	}
};


class TextureDecoder_BC5 : public TextureDecoder, public SingletonClass<TextureDecoder_BC5>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 16;
	}

	sint32 getTexelCountX(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->width + 3) / 4;
	}

	sint32 getTexelCountY(LatteTextureLoaderCtx* textureLoader) override
	{
		return (textureLoader->height + 3) / 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		optimizedDecodeLoops<uint64, 2, false, true>(textureLoader, outputData);
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgBlock[4 * 4 * 2];
		texdec_bc5_float(blockData, rgBlock);
		float red = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 0];
		float green = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 1];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};
