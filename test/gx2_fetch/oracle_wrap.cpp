// The old fetch shader build (oracle_fetch.inc, from GX2_Shader.cpp) in
// namespace oracle over the core's precompiled header, guest addresses
// offsets into the test's memory, and calls into it for gx2_fetch_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/Core/LatteConst.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/ISA/LatteInstructions.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Shader.h"
#include "oracle.h"

static uint8_t* s_base;

uint32 memory_getVirtualOffsetFromPointer(void* ptr)
{
	return ptr ? (uint32)((uint8_t*)ptr - s_base) : MPTR_NULL;
}

namespace oracle
{
#include "oracle_fetch.inc"
}

void oracle_set_base(uint8_t* base)
{
	s_base = base;
}

uint32_t oracle_size(uint32_t attribs)
{
	return oracle::GX2::GX2CalcFetchShaderSizeEx(attribs, GX2FetchShader::FetchShaderType::NO_TESSELATION, 0);
}

void oracle_init(uint8_t* fetchShader, uint8_t* program, uint32_t attribs, uint8_t* descriptions)
{
	oracle::GX2::GX2InitFetchShaderEx((GX2FetchShader*)fetchShader, program, attribs, (oracle::GX2::GX2AttribDescription*)descriptions,
		GX2FetchShader::FetchShaderType::NO_TESSELATION, 0);
}

uint32_t oracle_ps_stack(uint8_t* pixelShader)
{
	return oracle::GX2::GX2GetPixelShaderStackEntries((GX2PixelShader_t*)pixelShader);
}
