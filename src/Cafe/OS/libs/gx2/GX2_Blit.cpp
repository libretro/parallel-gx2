#include "Common/precompiled.h"
#include "GX2_Blit.h"
#include "GX2_Command.h"
#include "GX2_Surface.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/common/OSCommon.h"
#include "GX2_Resource.h"
#include "Cafe/OS/libs/gx2/gx2_clear.h"

namespace GX2
{
	// sets the depth/stencil clear registers and updates clear values in DepthBuffer struct
	void GX2SetClearDepthStencil(GX2DepthBuffer* depthBuffer, float depthClearValue, uint8 stencilClearValue)
	{
		GX2ReserveCmdSpace(4);
		if (depthBuffer)
		{
			depthBuffer->clearDepth = depthClearValue;
			depthBuffer->clearStencil = stencilClearValue;
		}
		Latte::LATTE_DB_STENCIL_CLEAR stencilClearReg;
		stencilClearReg.set_clearValue(stencilClearValue);
		Latte::LATTE_DB_DEPTH_CLEAR depthClearReg;
		depthClearReg.set_clearValue(depthClearValue);
		gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 2),
			Latte::REGADDR::DB_STENCIL_CLEAR - 0xA000,
			stencilClearReg, depthClearReg);
	}

	// similar to GX2SetClearDepthStencil but only sets depth
	void GX2SetClearDepth(GX2DepthBuffer* depthBuffer, float depthClearValue)
	{
		GX2ReserveCmdSpace(3);
		if (depthBuffer)
			depthBuffer->clearDepth = depthClearValue;
		Latte::LATTE_DB_DEPTH_CLEAR depthClearReg;
		depthClearReg.set_clearValue(depthClearValue);
		gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 1),
			Latte::REGADDR::DB_DEPTH_CLEAR - 0xA000,
			depthClearReg);
	}

	// similar to GX2SetClearDepthStencil but only sets stencil
	void GX2SetClearStencil(GX2DepthBuffer* depthBuffer, uint8 stencilClearValue)
	{
		GX2ReserveCmdSpace(3);
		if (depthBuffer)
			depthBuffer->clearStencil = stencilClearValue;
		Latte::LATTE_DB_STENCIL_CLEAR stencilClearReg;
		stencilClearReg.set_clearValue(stencilClearValue);
		gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 1),
			Latte::REGADDR::DB_STENCIL_CLEAR - 0xA000,
			stencilClearReg);
	}

	// update DB_STENCIL_CLEAR and DB_STENCIL_CLEAR based on clear flags
	void _updateDepthStencilClearRegs(float depthClearValue, uint8 stencilClearValue, GX2ClearFlags clearFlags)
	{
		if ((clearFlags & GX2ClearFlags::SET_DEPTH_REG) != 0 && (clearFlags & GX2ClearFlags::SET_STENCIL_REG) != 0)
		{
			GX2ReserveCmdSpace(4);
			Latte::LATTE_DB_STENCIL_CLEAR stencilClearReg;
			stencilClearReg.set_clearValue(stencilClearValue);
			Latte::LATTE_DB_DEPTH_CLEAR depthClearReg;
			depthClearReg.set_clearValue(depthClearValue);
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 2),
				Latte::REGADDR::DB_STENCIL_CLEAR - 0xA000,
				stencilClearReg, depthClearReg);
		}
		else if ((clearFlags & GX2ClearFlags::SET_DEPTH_REG) != 0)
		{
			GX2ReserveCmdSpace(3);
			Latte::LATTE_DB_DEPTH_CLEAR depthClearReg;
			depthClearReg.set_clearValue(depthClearValue);
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 1),
				Latte::REGADDR::DB_DEPTH_CLEAR - 0xA000,
				depthClearReg);
		}
		else if ((clearFlags & GX2ClearFlags::SET_STENCIL_REG) != 0)
		{
			GX2ReserveCmdSpace(3);
			Latte::LATTE_DB_STENCIL_CLEAR stencilClearReg;
			stencilClearReg.set_clearValue(stencilClearValue);
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 1),
				Latte::REGADDR::DB_STENCIL_CLEAR - 0xA000,
				stencilClearReg);
		}
	}

	void SubmitHLEClear(GX2ColorBuffer* colorBuffer, float colorRGBA[4], GX2DepthBuffer* depthBuffer, float depthClearValue, uint8 stencilClearValue, bool clearColor, bool clearDepth, bool clearStencil)
	{
		GX2ReserveCmdSpace(50);
		uint32_t w[GX2C_CLEAR_WORDS];
		gx2c_clear_words(w, (const uint8_t*)colorBuffer, colorRGBA, (const uint8_t*)depthBuffer, depthClearValue, stencilClearValue,
			(clearColor ? 1 : 0) | (clearDepth ? 2 : 0) | (clearStencil ? 4 : 0));
		w[1] = memory_virtualToPhysical(w[1]);
		w[9] = memory_virtualToPhysical(w[9]);
		gx2WriteGather_submit(pm4HeaderType3(IT_HLE_CLEAR_COLOR_DEPTH_STENCIL, 23),
			w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], w[10], w[11],
			w[12], w[13], w[14], w[15], w[16], w[17], w[18], w[19], w[20], w[21], w[22]);
	}

	void GX2ClearColor(GX2ColorBuffer* colorBuffer, float r, float g, float b, float a)
	{
		if (colorBuffer && (colorBuffer->surface.resFlag & GX2_RESFLAG_USAGE_COLOR_BUFFER) != 0)
		{
			float colorRGBA[4] = { r, g, b, a };
			SubmitHLEClear(colorBuffer, colorRGBA, nullptr, 0.0f, 0, true, false, false);
		}
		else
		{
			debug_printf("GX2ClearColor() - unsupported surface flags\n");
		}
	}

	void GX2ClearBuffersEx(GX2ColorBuffer* colorBuffer, GX2DepthBuffer* depthBuffer, float r, float g, float b, float a, float depthClearValue, uint8 stencilClearValue, GX2ClearFlags clearFlags)
	{
		_updateDepthStencilClearRegs(depthClearValue, stencilClearValue, clearFlags);

		uint32 hleClearFlags = 0;
		if ((clearFlags & GX2ClearFlags::CLEAR_DEPTH) != 0)
			hleClearFlags |= 2;
		if ((clearFlags & GX2ClearFlags::CLEAR_STENCIL) != 0)
			hleClearFlags |= 4;
		hleClearFlags |= 1;

		float colorRGBA[4] = { r, g, b, a };
		SubmitHLEClear(colorBuffer, colorRGBA, depthBuffer, depthClearValue, stencilClearValue, true, (clearFlags & GX2ClearFlags::CLEAR_DEPTH) != 0, (clearFlags & GX2ClearFlags::CLEAR_STENCIL) != 0);
	}

	// always uses passed depthClearValue/stencilClearValue for clearing, even if clear flags dont specify value updates
	void GX2ClearDepthStencilEx(GX2DepthBuffer* depthBuffer, float depthClearValue, uint8 stencilClearValue, GX2ClearFlags clearFlags)
	{
		// no buffer, or one of no size
		if (!depthBuffer || depthBuffer->surface.width == 0 || depthBuffer->surface.height == 0)
		{
			// Super Smash Bros tries to clear an uninitialized depth surface?
			debug_printf("GX2ClearDepthStencilEx(): Attempting to clear invalid depthbuffer\n");
			return;
		}

		_updateDepthStencilClearRegs(depthClearValue, stencilClearValue, clearFlags);

		float colorRGBA[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		SubmitHLEClear(nullptr, colorRGBA, depthBuffer, depthClearValue, stencilClearValue, false, (clearFlags & GX2ClearFlags::CLEAR_DEPTH) != 0, (clearFlags & GX2ClearFlags::CLEAR_STENCIL) != 0);
	}

	void GX2BlitInit()
	{
		cafeExportRegister("gx2", GX2SetClearDepthStencil, LogType::GX2);
		cafeExportRegister("gx2", GX2SetClearDepth, LogType::GX2);
		cafeExportRegister("gx2", GX2SetClearStencil, LogType::GX2);
		
		cafeExportRegister("gx2", GX2ClearColor, LogType::GX2);
		cafeExportRegister("gx2", GX2ClearBuffersEx, LogType::GX2);
		cafeExportRegister("gx2", GX2ClearDepthStencilEx, LogType::GX2);
	}
}