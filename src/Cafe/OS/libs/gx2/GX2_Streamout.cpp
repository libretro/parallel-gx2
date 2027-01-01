#include "GX2_Streamout.h"
#include "GX2_Command.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/gx2/gx2_clear.h"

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

		if (!streamOutBuffer)
			return;
		uint32_t bufferAddr, bufferSize;
		gx2so_buffer((const uint8_t*)streamOutBuffer, &bufferAddr, &bufferSize);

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

		// a load or a reset; another mode is not known
		const uint32 control = mode <= 1 ? gx2so_update_control(mode, bufferIndex) : 0xFFFFFFFF;
		if (!streamOutBuffer || control == 0xFFFFFFFF)
		{
			cemu_assert_unimplemented();
			return;
		}
		GX2ReserveCmdSpace(6);
		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_STRMOUT_BUFFER_UPDATE, 5));
		gx2WriteGather_submitU32AsBE(control);
		gx2WriteGather_submitU32AsBE(MPTR_NULL);
		gx2WriteGather_submitU32AsBE(0);
		gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(streamOutBuffer->ctxPtr.GetMPTR()));
		gx2WriteGather_submitU32AsBE(0);
	}

	void GX2SaveStreamOutContext(uint32 bufferIndex, GX2StreamOutBuffer* streamOutBuffer)
	{
		if (bufferIndex >= GX2_MAX_STREAMOUT_BUFFERS)
		{
			cemu_assert_suspicious();
			debug_printf("GX2SaveStreamOutContext(): Set out-of-bounds buffer\n");
			return;
		}
		if (!streamOutBuffer)
			return;
		GX2ReserveCmdSpace(6);

		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_STRMOUT_BUFFER_UPDATE, 5));
		gx2WriteGather_submitU32AsBE(gx2so_update_control(2, bufferIndex));
		gx2WriteGather_submitU32AsBE(memory_virtualToPhysical(streamOutBuffer->ctxPtr.GetMPTR()));
		gx2WriteGather_submitU32AsBE(0);
		gx2WriteGather_submitU32AsBE(MPTR_NULL);
		gx2WriteGather_submitU32AsBE(0);
	}

	void GX2StreamoutInit()
	{
		cafeExportRegister("gx2", GX2SetStreamOutBuffer, LogType::GX2);
		cafeExportRegister("gx2", GX2SetStreamOutEnable, LogType::GX2);
		cafeExportRegister("gx2", GX2SetStreamOutContext, LogType::GX2);
		cafeExportRegister("gx2", GX2SaveStreamOutContext, LogType::GX2);
	}
}