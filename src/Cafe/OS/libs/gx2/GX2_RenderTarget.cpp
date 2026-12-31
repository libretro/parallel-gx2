#include "Cafe/OS/common/OSCommon.h"
#include "GX2.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteDraw.h"

#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"

#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"

#include "GX2_Command.h"
#include "Cafe/OS/libs/gx2/gx2_rt.h"

// the buffers' registers in C (gx2_rt.c), on the guest's structs
static_assert(sizeof(GX2ColorBuffer) == GX2RT_COLOR_SIZE && offsetof(GX2ColorBuffer, reg_size) == 0x88, "the color buffer's layout");
static_assert(sizeof(GX2DepthBuffer) == GX2RT_DEPTH_SIZE && offsetof(GX2DepthBuffer, reg_size) == 0x90, "the depth buffer's layout");

void gx2Export_GX2InitColorBufferRegs(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2InitColorBufferRegs(0x{:08x})", hCPU->gpr[3]);
	ppcDefineParamStructPtr(colorBuffer, GX2ColorBuffer, 0);

	if (colorBuffer)
		gx2rt_color_regs((uint8_t*)colorBuffer);

	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2InitDepthBufferRegs(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2InitDepthBufferRegs(0x{:08x})", hCPU->gpr[3]);
	ppcDefineParamStructPtr(depthBuffer, GX2DepthBuffer, 0);

	if (depthBuffer)
		gx2rt_depth_regs((uint8_t*)depthBuffer);

	osLib_returnFromFunction(hCPU, 0);
}


void gx2Export_GX2SetColorBuffer(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2SetColorBuffer(0x{:08x}, {})", hCPU->gpr[3], hCPU->gpr[4]);
	// no buffer, or a target past the eight (it would set other registers)
	if (hCPU->gpr[3] == MPTR_NULL || hCPU->gpr[4] >= GX2RT_TARGETS)
	{
		cemuLog_log(LogType::APIErrors, "GX2SetColorBuffer: no buffer or target {} past the eight", hCPU->gpr[4]);
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	GX2::GX2ReserveCmdSpace(20);

	GX2ColorBuffer* colorBufferBE = (GX2ColorBuffer*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);

#ifdef CEMU_DEBUG_ASSERT
	cemuLog_log(LogType::GX2, "ColorBuffer tileMode {:01x} PhysAddr {:08x} fmt {:04x} res {}x{} Mip {} Slice {}", (uint32)colorBufferBE->surface.tileMode.value(), (uint32)colorBufferBE->surface.imagePtr, (uint32)colorBufferBE->surface.format.value(), (uint32)colorBufferBE->surface.width, (uint32)colorBufferBE->surface.height, (uint32)colorBufferBE->viewMip, (uint32)colorBufferBE->viewFirstSlice);
#endif

	uint32 colorBufferBase, swizzleXor;
	gx2rt_color_base((const uint8_t*)colorBufferBE, &colorBufferBase, &swizzleXor);
	colorBufferBase = memory_virtualToPhysical(colorBufferBase) ^ swizzleXor;
	Latte::E_GX2TILEMODE tileMode = colorBufferBE->surface.tileMode;
	// set color buffer pointer for render target
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 2));
	gx2WriteGather_submitU32AsBE(mmCB_COLOR0_BASE - 0xA000 + hCPU->gpr[4]);
	gx2WriteGather_submitU32AsBE(colorBufferBase);
	// set color buffer size
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 2));
	gx2WriteGather_submitU32AsBE(mmCB_COLOR0_SIZE - 0xA000 + hCPU->gpr[4]);
	gx2WriteGather_submitU32AsBE((uint32)colorBufferBE->reg_size);

	cemu_assert_debug(tileMode != Latte::E_GX2TILEMODE::TM_LINEAR_SPECIAL);

	// set mmCB_COLOR*_VIEW
	gx2WriteGather_submit(
		pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
		mmCB_COLOR0_VIEW - 0xA000 + hCPU->gpr[4],
		colorBufferBE->reg_view);

	// todo: mmCB_COLOR0_TILE and mmCB_COLOR0_FRAG

	// set mmCB_COLOR*_INFO
	gx2WriteGather_submit(
		pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
		mmCB_COLOR0_INFO - 0xA000 + hCPU->gpr[4],
		colorBufferBE->reg_info);

	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2SetDepthBuffer(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2SetDepthBuffer(0x{:08x})", hCPU->gpr[3]);
	if (hCPU->gpr[3] == MPTR_NULL)
	{
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	GX2::GX2ReserveCmdSpace(20);

	GX2DepthBuffer* depthBufferBE = (GX2DepthBuffer*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);

	cemuLog_log(LogType::GX2, "DepthBuffer tileMode {:01x} PhysAddr {:08x} fmt {:04x} res {}x{}", (uint32)depthBufferBE->surface.tileMode.value(), (uint32)depthBufferBE->surface.imagePtr, (uint32)depthBufferBE->surface.format.value(), (uint32)depthBufferBE->surface.width, (uint32)depthBufferBE->surface.height);

	uint32 viewMip = depthBufferBE->viewMip;

	// todo: current code for the PM4 packets is a hack, replace with proper implementation

	uint32 regHTileDataBase = memory_virtualToPhysical(depthBufferBE->surface.imagePtr)>>8;

	if( viewMip > 0 )
	{
		cemuLog_logDebug(LogType::Force, "GX2SetDepthBuffer: Unsupported non-zero mip ({}) Pointer: {:08x} Base: {:08x}", viewMip, regHTileDataBase, 0);
	}

	// setup depthbuffer info register
	const uint32 regDepthBufferInfo = gx2rt_depth_info((const uint8_t*)depthBufferBE);

	// set color buffer pointer for render target
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 1+1));
	gx2WriteGather_submitU32AsBE(mmDB_DEPTH_SIZE - 0xA000);
	gx2WriteGather_submitU32AsBE((uint32)depthBufferBE->reg_size); // hack
	// set color buffer size
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 1+3));
	gx2WriteGather_submitU32AsBE(mmDB_DEPTH_BASE - 0xA000);

	gx2WriteGather_submitU32AsBE(0); // DB_DEPTH_BASE
	gx2WriteGather_submitU32AsBE(regDepthBufferInfo); // DB_DEPTH_INFO
	gx2WriteGather_submitU32AsBE(regHTileDataBase); // DB_HTILE_DATA_BASE

	// set DB_DEPTH_VIEW
	const uint32 db_view = gx2rt_view(depthBufferBE->viewFirstSlice, depthBufferBE->viewNumSlices);
	gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 2));
	gx2WriteGather_submitU32AsBE(mmDB_DEPTH_VIEW - 0xA000);
	gx2WriteGather_submitU32AsBE(db_view);

	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2SetDRCBuffer(PPCInterpreter_t* hCPU)
{
	Latte::E_GX2SURFFMT format = (Latte::E_GX2SURFFMT)hCPU->gpr[6];
	LatteGPUState.drcBufferUsesSRGB = HAS_FLAG(format, Latte::E_GX2SURFFMT::FMT_BIT_SRGB);
	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2MarkScanBufferCopied(PPCInterpreter_t* hCPU)
{
	uint32 scanTarget = hCPU->gpr[3];
	if( scanTarget == GX2_SCAN_TARGET_TV )
	{
		GX2::GX2ReserveCmdSpace(10);

		uint32 physAddr = (MEMORY_TILINGAPERTURE_AREA_ADDR+0x200000);

		gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_HLE_COPY_COLORBUFFER_TO_SCANBUFFER, 9));
		gx2WriteGather_submitU32AsBE(physAddr);
		gx2WriteGather_submitU32AsBE(1920);
		gx2WriteGather_submitU32AsBE(1080);

		gx2WriteGather_submitU32AsBE(1920); // pitch
		gx2WriteGather_submitU32AsBE(4); // tileMode
		gx2WriteGather_submitU32AsBE(0); // swizzle

		gx2WriteGather_submitU32AsBE(0);
		gx2WriteGather_submitU32AsBE((uint32)Latte::E_GX2SURFFMT::R8_G8_B8_A8_UNORM);
		gx2WriteGather_submitU32AsBE(scanTarget);
	}

	osLib_returnFromFunction(hCPU, 0);
}
