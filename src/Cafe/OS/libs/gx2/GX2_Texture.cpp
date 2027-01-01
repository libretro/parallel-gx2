#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "GX2.h"
#include "GX2_Texture.h"

#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteDraw.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/OS/libs/gx2/gx2_tex.h"
#include "Cafe/OS/libs/gx2/gx2_stw.h"

namespace GX2
{
	using namespace Latte;

	/****** Texture functions ******/

	// the texture's registers and the sampler's words in C (gx2_tex.c), on
	// the guest's structs
	static_assert(sizeof(GX2Texture) == GX2T_SIZE && offsetof(GX2Texture, regTexWord0) == 0x88, "the texture's layout");
	static_assert(sizeof(GX2Sampler) == GX2SMP_SIZE, "the sampler's layout");
	static_assert(Latte::GPU_LIMITS::NUM_TEXTURES_PER_STAGE == GX2T_UNITS && Latte::GPU_LIMITS::NUM_SAMPLERS_PER_STAGE == GX2T_UNITS, "the units");

	void GX2InitTextureRegs(GX2Texture* texture)
	{
		if (!texture)
			return;
		gx2t_init_regs((uint8_t*)texture);
	}

	// the words of gx2_stw.c into the command buffer
	static void _GX2SubmitTextureWords(const uint32* words, uint32 count)
	{
		GX2ReserveCmdSpace(count);
		for (uint32 i = 0; i < count; i++)
			gx2WriteGather_submitU32AsBE(words[i]);
	}

	void _GX2SetTexture(GX2Texture* tex, uint32 stage, uint32 textureUnitIndex)
	{
		// a unit past the stage's would set another stage's or none's
		if (!tex || textureUnitIndex >= GX2T_UNITS)
		{
			cemuLog_log(LogType::APIErrors, "GX2Set*Texture: no texture or unit {} past the stage's", textureUnitIndex);
			return;
		}
		uint32 imagePtr, mipPtr;
		gx2t_addresses((const uint8_t*)tex, &imagePtr, &mipPtr);
		uint32 words[GX2W_MAX];
		_GX2SubmitTextureWords(words, gx2w_texture_words(words, (const uint8_t*)tex, stage, textureUnitIndex,
			memory_virtualToPhysical(imagePtr), memory_virtualToPhysical(mipPtr)));
	}

	void GX2SetPixelTexture(GX2Texture* tex, uint32 texUnit)
	{
		_GX2SetTexture(tex, GX2W_PIXEL, texUnit);
	}

	void GX2SetVertexTexture(GX2Texture* tex, uint32 texUnit)
	{
		_GX2SetTexture(tex, GX2W_VERTEX, texUnit);
	}

	void GX2SetGeometryTexture(GX2Texture* tex, uint32 texUnit)
	{
		_GX2SetTexture(tex, GX2W_GEOMETRY, texUnit);
	}

	void GX2SetComputeTexture(GX2Texture* tex, uint32 texUnit)
	{
		GX2SetVertexTexture(tex, texUnit);
	}

	/****** Sampler functions ******/

	void GX2InitSampler(GX2Sampler* sampler, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP clampXYZ, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_XY_FILTER filterMinMag)
	{
		if (sampler)
			gx2smp_init((uint8_t*)sampler, (uint32)clampXYZ, (uint32)filterMinMag);
	}

	void GX2InitSamplerXYFilter(GX2Sampler* sampler, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_XY_FILTER magFilter, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_XY_FILTER minFilter, uint32 maxAnisoRatio)
	{
		if (sampler)
			gx2smp_xy_filter((uint8_t*)sampler, (uint32)magFilter, (uint32)minFilter, maxAnisoRatio);
	}

	void GX2InitSamplerZMFilter(GX2Sampler* sampler, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_Z_FILTER zFilter, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_Z_FILTER mipFilter)
	{
		if (sampler)
			gx2smp_zm_filter((uint8_t*)sampler, (uint32)zFilter, (uint32)mipFilter);
	}

	void GX2InitSamplerLOD(GX2Sampler* sampler, float minLod, float maxLod, float lodBias)
	{
		if (sampler)
			gx2smp_lod((uint8_t*)sampler, minLod, maxLod, lodBias);
	}

	void GX2InitSamplerClamping(GX2Sampler* sampler, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP clampX, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP clampY, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP clampZ)
	{
		if (sampler)
			gx2smp_clamping((uint8_t*)sampler, (uint32)clampX, (uint32)clampY, (uint32)clampZ);
	}

	void GX2InitSamplerBorderType(GX2Sampler* sampler, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_BORDER_COLOR_TYPE borderColorType)
	{
		if (sampler)
			gx2smp_border((uint8_t*)sampler, (uint32)borderColorType);
	}

	void GX2InitSamplerDepthCompare(GX2Sampler* sampler, LATTE_SQ_TEX_SAMPLER_WORD0_0::E_DEPTH_COMPARE depthCompareFunction)
	{
		if (sampler)
			gx2smp_depth_compare((uint8_t*)sampler, (uint32)depthCompareFunction);
	}

	// a sampler past the stage's would set another stage's
	void GX2SetPixelSampler(GX2Sampler* sampler, uint32 samplerIndex)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitTextureWords(words, gx2w_sampler_words(words, (const uint8_t*)sampler, GX2W_PIXEL, samplerIndex));
	}

	void GX2SetVertexSampler(GX2Sampler* sampler, uint32 vertexSamplerIndex)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitTextureWords(words, gx2w_sampler_words(words, (const uint8_t*)sampler, GX2W_VERTEX, vertexSamplerIndex));
	}

	void GX2SetGeometrySampler(GX2Sampler* sampler, uint32 geometrySamplerIndex)
	{
		uint32 words[GX2W_MAX];
		_GX2SubmitTextureWords(words, gx2w_sampler_words(words, (const uint8_t*)sampler, GX2W_GEOMETRY, geometrySamplerIndex));
	}

	void GX2SetComputeSampler(GX2Sampler* sampler, uint32 computeSamplerIndex)
	{
		GX2SetVertexSampler(sampler, computeSamplerIndex); // uses vertex shader stage
	}

	static void GX2SetSamplerBorderColor(uint32 stage, uint32 samplerIndex, float red, float green, float blue, float alpha)
	{
		const float rgbaf[4] = { red, green, blue, alpha };
		uint32 rgba[4];
		memcpy(rgba, rgbaf, sizeof(rgba));
		uint32 words[GX2W_MAX];
		_GX2SubmitTextureWords(words, gx2w_border_words(words, stage, samplerIndex, rgba));
	}

	void GX2SetPixelSamplerBorderColor(uint32 pixelSamplerIndex, float red, float green, float blue, float alpha)
	{
		GX2SetSamplerBorderColor(GX2W_PIXEL, pixelSamplerIndex, red, green, blue, alpha);
	}

	void GX2SetVertexSamplerBorderColor(uint32 vertexSamplerIndex, float red, float green, float blue, float alpha)
	{
		GX2SetSamplerBorderColor(GX2W_VERTEX, vertexSamplerIndex, red, green, blue, alpha);
	}

	void GX2SetGeometrySamplerBorderColor(uint32 geometrySamplerIndex, float red, float green, float blue, float alpha)
	{
		GX2SetSamplerBorderColor(GX2W_GEOMETRY, geometrySamplerIndex, red, green, blue, alpha);
	}

	void GX2TextureInit()
	{
		// texture
		cafeExportRegister("gx2", GX2InitTextureRegs, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPixelTexture, LogType::GX2);
		cafeExportRegister("gx2", GX2SetVertexTexture, LogType::GX2);
		cafeExportRegister("gx2", GX2SetGeometryTexture, LogType::GX2);
		cafeExportRegister("gx2", GX2SetComputeTexture, LogType::GX2);

		// sampler
		cafeExportRegister("gx2", GX2InitSampler, LogType::GX2);
		cafeExportRegister("gx2", GX2InitSamplerXYFilter, LogType::GX2);
		cafeExportRegister("gx2", GX2InitSamplerZMFilter, LogType::GX2);
		cafeExportRegister("gx2", GX2InitSamplerLOD, LogType::GX2);
		cafeExportRegister("gx2", GX2InitSamplerClamping, LogType::GX2);
		cafeExportRegister("gx2", GX2InitSamplerBorderType, LogType::GX2);
		cafeExportRegister("gx2", GX2InitSamplerDepthCompare, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPixelSampler, LogType::GX2);
		cafeExportRegister("gx2", GX2SetVertexSampler, LogType::GX2);
		cafeExportRegister("gx2", GX2SetGeometrySampler, LogType::GX2);
		cafeExportRegister("gx2", GX2SetComputeSampler, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPixelSamplerBorderColor, LogType::GX2);
		cafeExportRegister("gx2", GX2SetVertexSamplerBorderColor, LogType::GX2);
		cafeExportRegister("gx2", GX2SetGeometrySamplerBorderColor, LogType::GX2);
	}

};
