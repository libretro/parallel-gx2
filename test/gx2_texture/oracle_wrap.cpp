// The old GX2 texture registers and sampler words (oracle_texture.inc, from
// GX2_Texture.cpp) in namespace oracle over the core's precompiled header,
// and flat calls into them for gx2_texture_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Texture.h"
#include "oracle.h"

namespace oracle
{
	namespace GX2
	{
		// as GX2_Surface.cpp has it
		Latte::E_ENDIAN_SWAP GetSurfaceFormatSwapMode(Latte::E_GX2SURFFMT fmt)
		{
			return Latte::E_ENDIAN_SWAP::SWAP_NONE;
		}
		using ::GX2::GX2Texture;
		using ::GX2::GX2Sampler;
	}
#include "oracle_texture.inc"
}

using namespace Latte;
#define T(p) ((::GX2::GX2Texture*)(p))
#define S(p) ((::GX2::GX2Sampler*)(p))

void oracle_init_regs(uint8_t* texture)
{
	oracle::GX2::GX2InitTextureRegs(T(texture));
}

void oracle_addresses(uint8_t* texture, uint32_t* image, uint32_t* mip)
{
	oracle::GX2::TextureAddresses(T(texture), image, mip);
}

void oracle_smp_init(uint8_t* s, uint32_t clamp, uint32_t filter)
{
	oracle::GX2::GX2InitSampler(S(s), (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP)clamp, (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_XY_FILTER)filter);
}

void oracle_smp_xy(uint8_t* s, uint32_t mag, uint32_t min, uint32_t aniso)
{
	oracle::GX2::GX2InitSamplerXYFilter(S(s), (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_XY_FILTER)mag, (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_XY_FILTER)min, aniso);
}

void oracle_smp_zm(uint8_t* s, uint32_t z, uint32_t mip)
{
	oracle::GX2::GX2InitSamplerZMFilter(S(s), (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_Z_FILTER)z, (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_Z_FILTER)mip);
}

void oracle_smp_lod(uint8_t* s, float minLod, float maxLod, float bias)
{
	oracle::GX2::GX2InitSamplerLOD(S(s), minLod, maxLod, bias);
}

void oracle_smp_clamping(uint8_t* s, uint32_t x, uint32_t y, uint32_t z)
{
	oracle::GX2::GX2InitSamplerClamping(S(s), (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP)x, (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP)y, (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_CLAMP)z);
}

void oracle_smp_border(uint8_t* s, uint32_t type)
{
	oracle::GX2::GX2InitSamplerBorderType(S(s), (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_BORDER_COLOR_TYPE)type);
}

void oracle_smp_depth(uint8_t* s, uint32_t func)
{
	oracle::GX2::GX2InitSamplerDepthCompare(S(s), (LATTE_SQ_TEX_SAMPLER_WORD0_0::E_DEPTH_COMPARE)func);
}
