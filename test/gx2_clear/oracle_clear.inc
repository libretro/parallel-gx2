// from GX2_Blit.cpp, GX2_Query.cpp and GX2_Streamout.cpp, their Init calls
// left out

// GX2_Blit.cpp
namespace GX2
{
	// sets the depth/stencil clear registers and updates clear values in DepthBuffer struct
	void GX2SetClearDepthStencil(GX2DepthBuffer* depthBuffer, float depthClearValue, uint8 stencilClearValue)
	{
		GX2ReserveCmdSpace(4);
		depthBuffer->clearDepth = depthClearValue;
		depthBuffer->clearStencil = stencilClearValue;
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
		uint32 hleClearFlags = 0;
		if (clearColor)
			hleClearFlags |= 1;
		if (clearDepth)
			hleClearFlags |= 2;
		if (clearStencil)
			hleClearFlags |= 4;
		// color buffer
		MPTR colorPhysAddr = MPTR_NULL;
		uint32 colorFormat = 0;
		uint32 colorTileMode = 0;
		uint32 colorWidth = 0;
		uint32 colorHeight = 0;
		uint32 colorPitch = 0;
		uint32 colorFirstSlice = 0;
		uint32 colorNumSlices = 0;
		if (colorBuffer != nullptr)
		{
			colorPhysAddr = memory_virtualToPhysical(colorBuffer->surface.imagePtr);
			colorFormat = (uint32)colorBuffer->surface.format.value();
			colorTileMode = (uint32)colorBuffer->surface.tileMode.value();
			colorWidth = colorBuffer->surface.width;
			colorHeight = colorBuffer->surface.height;
			colorPitch = colorBuffer->surface.pitch;
			colorFirstSlice = colorBuffer->viewFirstSlice;
			colorNumSlices = colorBuffer->viewNumSlices;
		}
		// depth buffer
		MPTR depthPhysAddr = MPTR_NULL;
		uint32 depthFormat = 0;
		uint32 depthTileMode = 0;
		uint32 depthWidth = 0;
		uint32 depthHeight = 0;
		uint32 depthPitch = 0;
		uint32 depthFirstSlice = 0;
		uint32 depthNumSlices = 0;
		if (depthBuffer != nullptr)
		{
			depthPhysAddr = memory_virtualToPhysical(depthBuffer->surface.imagePtr);
			depthFormat = (uint32)depthBuffer->surface.format.value();
			depthTileMode = (uint32)depthBuffer->surface.tileMode.value();
			depthWidth = depthBuffer->surface.width;
			depthHeight = depthBuffer->surface.height;
			depthPitch = depthBuffer->surface.pitch;
			depthFirstSlice = depthBuffer->viewFirstSlice;
			depthNumSlices = depthBuffer->viewNumSlices;
		}
		gx2WriteGather_submit(pm4HeaderType3(IT_HLE_CLEAR_COLOR_DEPTH_STENCIL, 23),
		hleClearFlags,
		colorPhysAddr,
		colorFormat,
		colorTileMode,
		colorWidth,
		colorHeight,
		colorPitch,
		colorFirstSlice,
		colorNumSlices,
		depthPhysAddr,
		depthFormat,
		depthTileMode,
		depthWidth,
		depthHeight,
		depthPitch,
		depthFirstSlice,
		depthNumSlices,
		(uint32)(colorRGBA[0] * 255.0f),
		(uint32)(colorRGBA[1] * 255.0f),
		(uint32)(colorRGBA[2] * 255.0f),
		(uint32)(colorRGBA[3] * 255.0f),
		*(uint32*)&depthClearValue,
		stencilClearValue&0xFF);
	}

	void GX2ClearColor(GX2ColorBuffer* colorBuffer, float r, float g, float b, float a)
	{
		if ((colorBuffer->surface.resFlag & GX2_RESFLAG_USAGE_COLOR_BUFFER) != 0)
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
		if (!depthBuffer && (depthBuffer->surface.width == 0 || depthBuffer->surface.height == 0))
		{
			// Super Smash Bros tries to clear an uninitialized depth surface?
			debug_printf("GX2ClearDepthStencilEx(): Attempting to clear invalid depthbuffer\n");
			return;
		}

		_updateDepthStencilClearRegs(depthClearValue, stencilClearValue, clearFlags);

		float colorRGBA[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		SubmitHLEClear(nullptr, colorRGBA, depthBuffer, depthClearValue, stencilClearValue, false, (clearFlags & GX2ClearFlags::CLEAR_DEPTH) != 0, (clearFlags & GX2ClearFlags::CLEAR_STENCIL) != 0);
	}

}

// GX2_Query.cpp
#define LATTE_GC_NUM_RB							2
#define _QUERY_REG_COUNT						8 // each reg/result is 64bits, little endian

namespace GX2
{
	struct GX2Query
	{
		// 4*2 sets of uint64 results
		uint32 reg[_QUERY_REG_COUNT * 2];
	};

	static_assert(sizeof(GX2Query) == 0x40);

	void _BeginOcclusionQuery(GX2Query* queryInfo, bool isGPUQuery)
	{
		if (isGPUQuery)
		{
			uint64 titleId = CafeSystem::GetForegroundTitleId();
			if (titleId == 0x00050000101c4c00ULL || titleId == 0x00050000101c4d00 || titleId == 0x0005000010116100) // XCX EU, US, JPN
			{
				// in XCX queries are used to determine if certain objects are visible
				// if we are not setting the result fast enough and the query still holds a value of 0 (which is the default for GPU queries)
				// then XCX will not render affected objects, causing flicker
				// note: This is a very old workaround. It may no longer be necessary since the introduction of full sync. Investigate
				*(uint64*)(queryInfo->reg + 2) = 0x100000;
			}
			else
			{
				GX2ReserveCmdSpace(5 * _QUERY_REG_COUNT);
				MPTR queryInfoPhys = memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(queryInfo));
				for (sint32 i = 0; i < _QUERY_REG_COUNT; i++)
				{
					gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_MEM_WRITE, 4));
					gx2WriteGather_submitU32AsBE((queryInfoPhys + i * 8) | 0x2);
					gx2WriteGather_submitU32AsBE(0x20000); // 0x20000 -> ?
					uint32 v = 0;
					if (i >= LATTE_GC_NUM_RB * 2)
						v |= 0x80000000;
					gx2WriteGather_submitU32AsBE(0);
					gx2WriteGather_submitU32AsBE(v);
				}
			}
		}
		else
		{
			memset(queryInfo, 0, 0x10); // size maybe GPU7_GC_NUM_RB*2*4 ?
			queryInfo->reg[LATTE_GC_NUM_RB * 4 + 0] = 0;
			queryInfo->reg[LATTE_GC_NUM_RB * 4 + 1] = _swapEndianU32('OCPU');
		}
		// todo: Set mmDB_RENDER_CONTROL
	}

	void GX2QueryBegin(uint32 queryType, GX2Query* query)
	{
		if (queryType == GX2_QUERY_TYPE_OCCLUSION_CPU)
		{
			_BeginOcclusionQuery(query, false);
		}
		else if (queryType == GX2_QUERY_TYPE_OCCLUSION_GPU)
		{
			_BeginOcclusionQuery(query, true);
		}
		else
		{
			debug_printf("GX2QueryBegin(): Unsupported type %d\n", queryType);
			debugBreakpoint();
			return;
		}
		// HLE packet
		GX2ReserveCmdSpace(2);
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_HLE_BEGIN_OCCLUSION_QUERY, 1));
		gx2WriteGather_submitU32AsBE(MEMPTR<GX2Query>(query).GetMPTR());
	}

	void GX2QueryEnd(uint32 queryType, GX2Query* query)
	{
		GX2ReserveCmdSpace(2);
		if (queryType == GX2_QUERY_TYPE_OCCLUSION_CPU || queryType == GX2_QUERY_TYPE_OCCLUSION_GPU)
		{
			// HLE packet
			gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_HLE_END_OCCLUSION_QUERY, 1));
			gx2WriteGather_submitU32AsBE(MEMPTR<GX2Query>(query).GetMPTR());
		}
		else
		{
			debug_printf("GX2QueryBegin(): Unsupported %d\n", queryType);
			debugBreakpoint();
			return;
		}
	}

	uint32 GX2QueryGetOcclusionResult(GX2Query* query, uint64be* resultOut)
	{
		if (query->reg[LATTE_GC_NUM_RB * 4 + 1] == _swapEndianU32('OCPU') && query->reg[LATTE_GC_NUM_RB * 4 + 0] == 0)
		{
			// CPU query result not ready
			return GX2_FALSE;
		}

		uint64 startValue = *(uint64*)(query->reg + 0);
		uint64 endValue = *(uint64*)(query->reg + 2);
		if ((startValue & 0x8000000000000000ULL) || (endValue & 0x8000000000000000ULL))
		{
			return GX2_FALSE;
		}
		*resultOut = endValue - startValue;
		return GX2_TRUE;
	}

	void GX2QueryBeginConditionalRender(uint32 queryType, GX2Query* query, uint32 dontWaitBool, uint32 pixelsMustPassBool)
	{
		GX2ReserveCmdSpace(3);

		uint32 flags = 0;
		if (pixelsMustPassBool)
			flags |= (1<<31);
		if (queryType == GX2_QUERY_TYPE_OCCLUSION_GPU)
			flags |= (1 << 13);
		else
			flags |= (2 << 13);

		flags |= ((dontWaitBool != 0) << 19);

		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_PREDICATION, 2));
		gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(MEMPTR<GX2Query>(query).GetMPTR()));
		gx2WriteGather_submitU32AsBE(flags);
	}

	void GX2QueryEndConditionalRender()
	{
		GX2ReserveCmdSpace(3);

		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_PREDICATION, 2));
		gx2WriteGather_submitU32AsBE(MPTR_NULL);
		gx2WriteGather_submitU32AsBE(0); // unknown / todo
	}

};

// GX2_Streamout.cpp
namespace GX2
{
	void GX2SetStreamOutBuffer(uint32 bufferIndex, GX2StreamOutBuffer* streamOutBuffer)
	{
		if (bufferIndex >= GX2_MAX_STREAMOUT_BUFFERS)
		{
			cemu_assert_suspicious();
			debug_printf("GX2SetStreamOutBuffer(): Set out-of-bounds buffer\n");
			return;
		}

		MPTR bufferAddr;
		uint32 bufferSize;
		if (streamOutBuffer->dataPtr.IsNull())
		{
			bufferAddr = streamOutBuffer->rBuffer.GetVirtualAddr();
			bufferSize = streamOutBuffer->rBuffer.GetSize();
		}
		else
		{
			bufferAddr = streamOutBuffer->dataPtr.GetMPTR();
			bufferSize = streamOutBuffer->size;
		}

		GX2ReserveCmdSpace(3 + 3);
		// set buffer size
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 1));
		gx2WriteGather_submitU32AsBE((mmVGT_STRMOUT_BUFFER_SIZE_0 + bufferIndex * 4) - 0xA000);
		gx2WriteGather_submitU32AsBE((bufferSize >> 2));
		// set buffer base
		uint32 physMem = memory_virtualToPhysical(bufferAddr);
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 1));
		gx2WriteGather_submitU32AsBE((mmVGT_STRMOUT_BUFFER_BASE_0 + bufferIndex * 4) - 0xA000);
		gx2WriteGather_submitU32AsBE((physMem >> 8));
		// todo: Research and send IT_STRMOUT_BASE_UPDATE (0x72)
		// note: Other stream out registers maybe set in GX2SetVertexShader() or GX2SetGeometryShader()
	}

	void GX2SetStreamOutEnable(uint32 enable)
	{
		cemu_assert_debug(enable == 0 || enable == 1);
		GX2ReserveCmdSpace(3);
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 1 + 1));
		gx2WriteGather_submitU32AsBE(mmVGT_STRMOUT_EN - 0xA000);
		gx2WriteGather_submitU32AsBE(enable & 1);
	}

	void GX2SetStreamOutContext(uint32 bufferIndex, GX2StreamOutBuffer* streamOutBuffer, uint32 mode)
	{
		if (bufferIndex >= GX2_MAX_STREAMOUT_BUFFERS)
		{
			cemu_assert_suspicious();
			debug_printf("GX2SetStreamOutContext(): Set out-of-bounds buffer\n");
			return;
		}

		GX2ReserveCmdSpace(6);
		if (mode == 0)
		{
			gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_STRMOUT_BUFFER_UPDATE, 5));
			gx2WriteGather_submitU32AsBE((2 << 1) | (bufferIndex << 8));
			gx2WriteGather_submitU32AsBE(MPTR_NULL);
			gx2WriteGather_submitU32AsBE(0);
			gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(streamOutBuffer->ctxPtr.GetMPTR()));
			gx2WriteGather_submitU32AsBE(0);
		}
		else if (mode == 1)
		{
			gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_STRMOUT_BUFFER_UPDATE, 5));
			gx2WriteGather_submitU32AsBE((0 << 1) | (bufferIndex << 8));
			gx2WriteGather_submitU32AsBE(MPTR_NULL);
			gx2WriteGather_submitU32AsBE(0);
			gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(streamOutBuffer->ctxPtr.GetMPTR()));
			gx2WriteGather_submitU32AsBE(0);
		}
		else
		{
			cemu_assert_unimplemented();
		}
	}

	void GX2SaveStreamOutContext(uint32 bufferIndex, GX2StreamOutBuffer* streamOutBuffer)
	{
		if (bufferIndex >= GX2_MAX_STREAMOUT_BUFFERS)
		{
			cemu_assert_suspicious();
			debug_printf("GX2SaveStreamOutContext(): Set out-of-bounds buffer\n");
			return;
		}
		GX2ReserveCmdSpace(6);

		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_STRMOUT_BUFFER_UPDATE, 5));
		gx2WriteGather_submitU32AsBE(1 | (3 << 1) | (bufferIndex << 8));
		gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(streamOutBuffer->ctxPtr.GetMPTR()));
		gx2WriteGather_submitU32AsBE(0);
		gx2WriteGather_submitU32AsBE(MPTR_NULL);
		gx2WriteGather_submitU32AsBE(0);
	}

}
