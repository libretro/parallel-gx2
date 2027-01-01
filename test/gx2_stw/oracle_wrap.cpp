// The old state and texture setters (oracle_state.inc, oracle_state_h.inc,
// oracle_tex.inc and oracle_tex_h.inc, from GX2_State.cpp, GX2_State.h,
// GX2_Texture.cpp and GX2_Texture.h) in namespace oracle over the core's
// precompiled header, the command buffer stood in for by a buffer the words
// are read back from, guest memory by a buffer of the test's, and calls
// into them for gx2_stw_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Surface.h"
#include "Cafe/OS/libs/gx2/gx2_regs.h"
#include "Cafe/OS/libs/gx2/gx2_tex.h"
#include "Cafe/OS/libs/gx2/gx2_stw.h"
#include "oracle.h"

static uint32be s_buffer[64];
static uint8_t s_memory[0x10000];
// the guest's memory MEMPTR reaches through
uint8* memory_base = s_memory;

namespace GX2
{
	GX2PerCoreCBState s_perCoreCBState[Espresso::CORE_COUNT];
	void GX2Command_ReadAhead(uint32 coreIndex) {}
	void GX2ReserveCmdSpace(uint32 reservedFreeSpaceInU32) {}
}

void gx2WriteGather_submitU32AsBE(uint32 v)
{
	*GX2::s_perCoreCBState[0].currentWritePtr++ = v;
}

uint32 PPCInterpreter_getCurrentCoreIndex()
{
	return 0;
}

uint32 memory_virtualToPhysical(uint32 virtualOffset)
{
	return virtualOffset ^ 0x40000000; // not the virtual address itself
}

static void Begin()
{
	GX2::s_perCoreCBState[0].bufferPtr = s_buffer;
	GX2::s_perCoreCBState[0].bufferSizeInU32s = 64;
	GX2::s_perCoreCBState[0].currentWritePtr = s_buffer;
	GX2::s_perCoreCBState[0].readAheadAt = GX2::kReadAheadNever;
}

static uint32_t End(uint32_t* words)
{
	const uint32_t n = (uint32_t)(GX2::s_perCoreCBState[0].currentWritePtr - s_buffer);
	for (uint32_t i = 0; i < n; i++)
		words[i] = s_buffer[i];
	return n;
}

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}

	namespace GX2
	{
		using ::GX2::GX2ReserveCmdSpace;
	}
#include "oracle_state_h.inc"
#include "oracle_state.inc"
#include "oracle_tex_h.inc"
#include "oracle_tex.inc"
}

using namespace Latte;
namespace O = oracle::GX2;

uint8_t* oracle_memory(void)
{
	return s_memory;
}

uint32_t oracle_phys(uint32_t virt)
{
	return memory_virtualToPhysical(virt);
}

uint32_t oracle_reg(uint32_t kind, uint32_t addr, uint32_t* words)
{
	void* r = s_memory + addr;
	Begin();
	switch (kind)
	{
	case GX2W_ALPHA_TEST: O::GX2SetAlphaTestReg((O::GX2AlphaTestReg*)r); break;
	case GX2W_COLOR_CONTROL: O::GX2SetColorControlReg((O::GX2ColorControlReg*)r); break;
	case GX2W_POLYGON_CONTROL: O::GX2SetPolygonControlReg((O::GX2PolygonControlReg*)r); break;
	case GX2W_POLYGON_OFFSET: O::GX2SetPolygonOffsetReg((O::GX2PolygonOffsetReg*)r); break;
	case GX2W_VIEWPORT: O::GX2SetViewportReg((O::GX2ViewportReg*)r); break;
	case GX2W_SCISSOR: O::GX2SetScissorReg((O::GX2ScissorReg*)r); break;
	case GX2W_DEPTH_STENCIL: O::GX2SetDepthStencilControlReg((O::GX2DepthStencilControlReg*)r); break;
	case GX2W_STENCIL_MASK: O::GX2SetStencilMaskReg((O::GX2StencilMaskReg*)r); break;
	case GX2W_CHANNEL_MASKS: O::GX2SetTargetChannelMasksReg((O::GX2TargetChannelMaskReg*)r); break;
	case GX2W_BLEND_CONSTANT: O::GX2SetBlendConstantColorReg((O::GX2BlendConstantColorReg*)r); break;
	case GX2W_POINT_SIZE: O::GX2SetPointSizeReg((O::GX2PointSizeReg*)r); break;
	case GX2W_POINT_LIMITS: O::GX2SetPointLimitsReg((O::GX2PointLimitsReg*)r); break;
	}
	return End(words);
}

uint32_t oracle_blend(uint32_t addr, uint32_t* words)
{
	Begin();
	O::GX2SetBlendControlReg((O::GX2BlendControlReg*)(s_memory + addr));
	return End(words);
}

uint32_t oracle_clip(int rasterizer, int z_clip, int half_z, uint32_t which, uint32_t* words)
{
	Begin();
	if (which == 0)
		O::GX2SetRasterizerClipControl(rasterizer, z_clip);
	else if (which == 1)
		O::GX2SetRasterizerClipControlHalfZ(rasterizer, z_clip, half_z);
	else
		O::GX2SetRasterizerClipControlEx(rasterizer, z_clip, half_z);
	return End(words);
}

uint32_t oracle_depth_only(int test, int write, uint32_t func, uint32_t* words)
{
	Begin();
	O::GX2SetDepthOnlyControl(test, write, (LATTE_DB_DEPTH_CONTROL::E_ZFUNC)func);
	return End(words);
}

uint32_t oracle_depth_stencil(const uint32_t* f, uint32_t* words)
{
	typedef LATTE_DB_DEPTH_CONTROL D;
	Begin();
	O::GX2SetDepthStencilControl(f[0], f[1], (D::E_ZFUNC)f[2], f[3], f[4], (D::E_STENCILFUNC)f[5], (D::E_STENCILACTION)f[6], (D::E_STENCILACTION)f[7],
		(D::E_STENCILACTION)f[8], (D::E_STENCILFUNC)f[9], (D::E_STENCILACTION)f[10], (D::E_STENCILACTION)f[11], (D::E_STENCILACTION)f[12]);
	return End(words);
}

uint32_t oracle_stencil_mask(const uint8_t* m, uint32_t* words)
{
	Begin();
	O::GX2SetStencilMask(m[0], m[1], m[2], m[3], m[4], m[5]);
	return End(words);
}

uint32_t oracle_restart(uint32_t index, uint32_t* words)
{
	Begin();
	O::GX2SetPrimitiveRestartIndex(index);
	return End(words);
}

uint32_t oracle_special(uint32_t state, uint32_t enabled, uint32_t* words)
{
	Begin();
	O::GX2SetSpecialState((O::GX2_SPECIAL_STATE)state, enabled);
	return End(words);
}

uint32_t oracle_texture(uint32_t stage, uint32_t addr, uint32_t unit, uint32_t* words)
{
	O::GX2Texture* t = (O::GX2Texture*)(s_memory + addr);
	Begin();
	switch (stage)
	{
	case 0: O::GX2SetPixelTexture(t, unit); break;
	case 1: O::GX2SetVertexTexture(t, unit); break;
	case 2: O::GX2SetGeometryTexture(t, unit); break;
	default: O::GX2SetComputeTexture(t, unit); break;
	}
	return End(words);
}

uint32_t oracle_sampler(uint32_t stage, uint32_t addr, uint32_t index, uint32_t* words)
{
	O::GX2Sampler* s = (O::GX2Sampler*)(s_memory + addr);
	Begin();
	switch (stage)
	{
	case 0: O::GX2SetPixelSampler(s, index); break;
	case 1: O::GX2SetVertexSampler(s, index); break;
	case 2: O::GX2SetGeometrySampler(s, index); break;
	default: O::GX2SetComputeSampler(s, index); break;
	}
	return End(words);
}

uint32_t oracle_border(uint32_t stage, uint32_t index, const float* c, uint32_t* words)
{
	Begin();
	switch (stage)
	{
	case 0: O::GX2SetPixelSamplerBorderColor(index, c[0], c[1], c[2], c[3]); break;
	case 1: O::GX2SetVertexSamplerBorderColor(index, c[0], c[1], c[2], c[3]); break;
	default: O::GX2SetGeometrySamplerBorderColor(index, c[0], c[1], c[2], c[3]); break;
	}
	return End(words);
}
