#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "GX2.h"
#include "GX2_Texture.h"

#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteDraw.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/OS/libs/gx2/gx2_tex.h"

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

	void _GX2SetTexture(GX2Texture* tex, Latte::REGADDR baseRegister, uint32 textureUnitIndex)
	{
		// a unit past the stage's would set another stage's or none's
		if (!tex || textureUnitIndex >= GX2T_UNITS)
		{
			cemuLog_log(LogType::APIErrors, "GX2Set*Texture: no texture or unit {} past the stage's", textureUnitIndex);
			return;
		}
		GX2ReserveCmdSpace(2 + 7);

		uint32 imagePtr, mipPtr;
		gx2t_addresses((const uint8_t*)tex, &imagePtr, &mipPtr);

		gx2WriteGather_submit(pm4HeaderType3(IT_SET_RESOURCE, 8),
			baseRegister + textureUnitIndex * 7 - mmSQ_TEX_RESOURCE_WORD0,
			tex->regTexWord0,
			tex->regTexWord1,
			memory_virtualToPhysical(imagePtr) >> 8,
			memory_virtualToPhysical(mipPtr) >> 8,
			tex->regTexWord4,
			tex->regTexWord5,
			tex->regTexWord6);
	}

	void GX2SetPixelTexture(GX2Texture* tex, uint32 texUnit)
	{
		_GX2SetTexture(tex, Latte::REGADDR::SQ_TEX_RESOURCE_WORD0_N_PS, texUnit);
	}

	void GX2SetVertexTexture(GX2Texture* tex, uint32 texUnit)
	{
		_GX2SetTexture(tex, Latte::REGADDR::SQ_TEX_RESOURCE_WORD0_N_VS, texUnit);
	}

	void GX2SetGeometryTexture(GX2Texture* tex, uint32 texUnit)
	{
		_GX2SetTexture(tex, Latte::REGADDR::SQ_TEX_RESOURCE_WORD0_N_GS, texUnit);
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

	void _GX2SetSampler(GX2Sampler* sampler, uint32 samplerIndex)
	{
		if (!sampler)
			return;
		GX2ReserveCmdSpace(5);
		gx2WriteGather_submit(pm4HeaderType3(IT_SET_SAMPLER, 1 + 3),
			samplerIndex * 3,
			sampler->word0, sampler->word1, sampler->word2);
	}

	void GX2SetPixelSampler(GX2Sampler* sampler, uint32 samplerIndex)
	{
		if (samplerIndex >= GX2T_UNITS)
			return; // another stage's
		_GX2SetSampler(sampler, samplerIndex + SAMPLER_BASE_INDEX_PIXEL);
	}

	void GX2SetVertexSampler(GX2Sampler* sampler, uint32 vertexSamplerIndex)
	{
		if (vertexSamplerIndex >= GX2T_UNITS)
			return; // another stage's
		_GX2SetSampler(sampler, vertexSamplerIndex + SAMPLER_BASE_INDEX_VERTEX);
	}

	void GX2SetGeometrySampler(GX2Sampler* sampler, uint32 geometrySamplerIndex)
	{
		if (geometrySamplerIndex >= GX2T_UNITS)
			return; // another stage's
		_GX2SetSampler(sampler, geometrySamplerIndex + SAMPLER_BASE_INDEX_GEOMETRY);
	}

	void GX2SetComputeSampler(GX2Sampler* sampler, uint32 computeSamplerIndex)
	{
		if (computeSamplerIndex >= GX2T_UNITS)
			return; // another stage's
		_GX2SetSampler(sampler, computeSamplerIndex + SAMPLER_BASE_INDEX_VERTEX); // uses vertex shader stage
	}

	void GX2SetSamplerBorderColor(uint32 registerBaseOffset, uint32 samplerIndex, float red, float green, float blue, float alpha)
	{
		if (samplerIndex >= GX2T_UNITS)
			return; // another stage's
		GX2ReserveCmdSpace(6);
		gx2WriteGather_submit(
			pm4HeaderType3(IT_SET_CONFIG_REG, 1 + 4),
			registerBaseOffset + samplerIndex * 4 - LATTE_REG_BASE_CONFIG,
			red, green, blue, alpha);
	}

	void GX2SetPixelSamplerBorderColor(uint32 pixelSamplerIndex, float red, float green, float blue, float alpha)
	{
		GX2SetSamplerBorderColor(REGADDR::TD_PS_SAMPLER0_BORDER_RED, pixelSamplerIndex, red, green, blue, alpha);
	}

	void GX2SetVertexSamplerBorderColor(uint32 vertexSamplerIndex, float red, float green, float blue, float alpha)
	{
		GX2SetSamplerBorderColor(REGADDR::TD_VS_SAMPLER0_BORDER_RED, vertexSamplerIndex, red, green, blue, alpha);
	}

	void GX2SetGeometrySamplerBorderColor(uint32 geometrySamplerIndex, float red, float green, float blue, float alpha)
	{
		GX2SetSamplerBorderColor(REGADDR::TD_GS_SAMPLER0_BORDER_RED, geometrySamplerIndex, red, green, blue, alpha);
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
