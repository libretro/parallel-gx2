// The old GX2 state registers (oracle_state.inc and oracle_state_h.inc, from
// GX2_State.cpp and GX2_State.h) in
// namespace oracle over the core's precompiled header, the command buffer
// stood in for by a buffer the words are read back from, and calls into
// them for gx2_regs_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "oracle.h"

// the command buffer the old Set calls write to
static uint32be s_buffer[64];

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
	namespace GX2
	{
		using ::GX2::GX2ReserveCmdSpace;
	}
#include "oracle_state_h.inc"
#include "oracle_state.inc"
}

using namespace Latte;
namespace O = oracle::GX2;

void oracle_alpha_test(uint8_t* reg, uint32_t enable, uint32_t func, float ref)
{
	O::GX2InitAlphaTestReg((O::GX2AlphaTestReg*)reg, enable, (O::GX2_ALPHAFUNC)func, ref);
}

void oracle_color_control(uint8_t* reg, uint32_t logicOp, uint32_t mask, uint32_t multi, uint32_t enable)
{
	O::GX2InitColorControlReg((O::GX2ColorControlReg*)reg, (O::GX2_LOGICOP)logicOp, mask, multi, enable);
}

void oracle_polygon_control(uint8_t* reg, const uint32_t a[9])
{
	O::GX2InitPolygonControlReg((O::GX2PolygonControlReg*)reg, (LATTE_PA_SU_SC_MODE_CNTL::E_FRONTFACE)a[0], a[1], a[2],
		(LATTE_PA_SU_SC_MODE_CNTL::E_POLYGONMODE)a[3], (LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE)a[4], (LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE)a[5], a[6], a[7], a[8]);
}

void oracle_polygon_offset(uint8_t* reg, const float a[5])
{
	O::GX2InitPolygonOffsetReg((O::GX2PolygonOffsetReg*)reg, a[0], a[1], a[2], a[3], a[4]);
}

uint32_t oracle_clip_control(uint32_t* words, bool rasterizer, bool zClip, bool halfZ)
{
	Begin();
	O::GX2SetRasterizerClipControlEx(rasterizer, zClip, halfZ);
	return End(words);
}

void oracle_viewport(uint8_t* reg, const float a[6])
{
	O::GX2InitViewportReg((O::GX2ViewportReg*)reg, a[0], a[1], a[2], a[3], a[4], a[5]);
}

void oracle_scissor(uint8_t* reg, const uint32_t a[4])
{
	O::GX2InitScissorReg((O::GX2ScissorReg*)reg, a[0], a[1], a[2], a[3]);
}

void oracle_scissor_get(uint8_t* reg, uint32_t out[4])
{
	uint32be v[4];
	O::GX2GetScissorReg((O::GX2ScissorReg*)reg, v, v + 1, v + 2, v + 3);
	for (int i = 0; i < 4; i++)
		out[i] = v[i];
}

#define DEPTH_ARGS(f) f[0] != 0, f[1] != 0, (LATTE_DB_DEPTH_CONTROL::E_ZFUNC)f[2], f[3] != 0, f[4] != 0, \
	(LATTE_DB_DEPTH_CONTROL::E_STENCILFUNC)f[5], (LATTE_DB_DEPTH_CONTROL::E_STENCILACTION)f[6], (LATTE_DB_DEPTH_CONTROL::E_STENCILACTION)f[7], \
	(LATTE_DB_DEPTH_CONTROL::E_STENCILACTION)f[8], (LATTE_DB_DEPTH_CONTROL::E_STENCILFUNC)f[9], (LATTE_DB_DEPTH_CONTROL::E_STENCILACTION)f[10], \
	(LATTE_DB_DEPTH_CONTROL::E_STENCILACTION)f[11], (LATTE_DB_DEPTH_CONTROL::E_STENCILACTION)f[12]

void oracle_depth_control(uint8_t* reg, const uint32_t f[13])
{
	O::GX2InitDepthStencilControlReg((O::GX2DepthStencilControlReg*)reg, DEPTH_ARGS(f));
}

uint32_t oracle_depth_control_set(uint32_t* words, const uint32_t f[13])
{
	Begin();
	O::GX2SetDepthStencilControl(DEPTH_ARGS(f));
	return End(words);
}

void oracle_depth_control_get(uint8_t* reg, uint32_t f[13])
{
	uint32be v[13];
	O::GX2GetDepthStencilControlReg((O::GX2DepthStencilControlReg*)reg, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10, v + 11, v + 12);
	for (int i = 0; i < 13; i++)
		f[i] = v[i];
}

uint32_t oracle_depth_only(uint32_t* words, bool test, bool write, uint32_t func)
{
	Begin();
	O::GX2SetDepthOnlyControl(test, write, (LATTE_DB_DEPTH_CONTROL::E_ZFUNC)func);
	return End(words);
}

void oracle_stencil_mask(uint8_t* reg, const uint32_t a[6])
{
	O::GX2InitStencilMaskReg((O::GX2StencilMaskReg*)reg, (uint8)a[0], (uint8)a[1], (uint8)a[2], (uint8)a[3], (uint8)a[4], (uint8)a[5]);
}

uint32_t oracle_stencil_mask_set(uint32_t* words, const uint32_t a[6])
{
	Begin();
	O::GX2SetStencilMask((uint8)a[0], (uint8)a[1], (uint8)a[2], (uint8)a[3], (uint8)a[4], (uint8)a[5]);
	return End(words);
}

void oracle_channel_masks(uint8_t* reg, const uint32_t t[8])
{
	O::GX2InitTargetChannelMasksReg((O::GX2TargetChannelMaskReg*)reg, (O::GX2_CHANNELMASK)t[0], (O::GX2_CHANNELMASK)t[1], (O::GX2_CHANNELMASK)t[2],
		(O::GX2_CHANNELMASK)t[3], (O::GX2_CHANNELMASK)t[4], (O::GX2_CHANNELMASK)t[5], (O::GX2_CHANNELMASK)t[6], (O::GX2_CHANNELMASK)t[7]);
}

void oracle_channel_masks_get(uint8_t* reg, uint32_t t[8])
{
	betype<O::GX2_CHANNELMASK> v[8];
	O::GX2GetTargetChannelMasksReg((O::GX2TargetChannelMaskReg*)reg, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7);
	for (int i = 0; i < 8; i++)
		t[i] = (uint32_t)v[i].value();
}

void oracle_blend_control(uint8_t* reg, const uint32_t a[8])
{
	O::GX2InitBlendControlReg((O::GX2BlendControlReg*)reg, a[0], (O::GX2_BLENDFACTOR)a[1], (O::GX2_BLENDFACTOR)a[2], (O::GX2_BLENDFUNC)a[3], a[4],
		(O::GX2_BLENDFACTOR)a[5], (O::GX2_BLENDFACTOR)a[6], (O::GX2_BLENDFUNC)a[7]);
}

void oracle_blend_constant(uint8_t* reg, const float a[4])
{
	O::GX2InitBlendConstantColorReg((O::GX2BlendConstantColorReg*)reg, a[0], a[1], a[2], a[3]);
}

void oracle_point_size(uint8_t* reg, float w, float h)
{
	O::GX2InitPointSizeReg((O::GX2PointSizeReg*)reg, w, h);
}

void oracle_point_limits(uint8_t* reg, float mn, float mx)
{
	O::GX2InitPointLimitsReg((O::GX2PointLimitsReg*)reg, mn, mx);
}

uint32_t oracle_special_state(uint32_t* words, uint32_t enable)
{
	Begin();
	O::GX2SetSpecialState(O::GX2_SPECIAL_STATE::FAST_CLEAR, enable);
	return End(words);
}
