// The old color and depth buffer registers (oracle_rt.inc, from
// GX2_RenderTarget.cpp, and oracle_export.inc, from GX2_Surface.cpp) in
// namespace oracle over the core's precompiled header, guest addresses taken
// one to one as the core does, and flat calls into them for gx2_rt_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Surface.h"
#include "oracle.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

// one to one, as MMU.cpp maps them
uint32 memory_virtualToPhysical(uint32 virtualOffset)
{
	return virtualOffset;
}

namespace oracle
{
#include "oracle_export.inc"
#include "oracle_rt.inc"
}

void oracle_color_regs(uint8_t* color)
{
	oracle::InitColorBufferRegs((GX2ColorBuffer*)color);
}

void oracle_depth_regs(uint8_t* depth)
{
	oracle::InitDepthBufferRegs((GX2DepthBuffer*)depth);
}

uint32_t oracle_color_base(uint8_t* color)
{
	return oracle::ColorBufferBase((GX2ColorBuffer*)color);
}

uint32_t oracle_depth_info(uint8_t* depth)
{
	return oracle::DepthBufferInfo((GX2DepthBuffer*)depth);
}

uint32_t oracle_depth_view(uint8_t* depth)
{
	return oracle::DepthBufferView((GX2DepthBuffer*)depth);
}
