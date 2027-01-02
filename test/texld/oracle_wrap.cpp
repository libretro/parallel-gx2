// The old texture loader (oracle_loader.inc: its start, input, the copy
// loops of AddrLibFastDecode.h and the readback's loops) in namespace oracle
// over the core's precompiled header, guest memory a buffer of the test's,
// and calls into it for texld_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "oracle.h"

typedef texld_t LatteTextureLoaderCtx;

uint8* memory_base;

uint8* memory_getPointerFromPhysicalOffset(uint32 physicalOffset)
{
	return memory_base + physicalOffset;
}

namespace CafeSystem
{
	uint64 GetForegroundTitleId()
	{
		return 0;
	}
}

#undef cemuLog_logDebug
#define cemuLog_logDebug(...) do {} while (0)

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void debugBreakpoint() {}

#include "oracle_loader.inc"
}

void oracle_setup(uint8_t* memory)
{
	memory_base = memory;
}

void oracle_begin(texld_t* ld, uint32_t slice, uint32_t mip, uint32_t image, uint32_t mipAddr, uint32_t format, uint32_t dim,
	uint32_t width, uint32_t height, uint32_t depth, uint32_t levels, uint32_t pitch, uint32_t tileMode, uint32_t swizzle)
{
	oracle::LatteTextureLoader_begin(ld, slice, mip, image, mipAddr, (Latte::E_GX2SURFFMT)format, (Latte::E_DIM)dim, width, height, depth, levels, pitch, (Latte::E_HWTILEMODE)tileMode, swizzle);
}

uint8_t* oracle_get_input(texld_t* ld, int32_t x, int32_t y)
{
	return oracle::LatteTextureLoader_GetInput(ld, x, y);
}

template<bool enc, bool comp>
static void copy(texld_t* ld, uint8_t* data, uint32_t bytes)
{
	switch (bytes)
	{
	case 1: oracle::optimizedDecodeLoops<uint8, 1, enc, comp>(ld, data); break;
	case 2: oracle::optimizedDecodeLoops<uint16, 1, enc, comp>(ld, data); break;
	case 4: oracle::optimizedDecodeLoops<uint32, 1, enc, comp>(ld, data); break;
	case 8: oracle::optimizedDecodeLoops<uint64, 1, enc, comp>(ld, data); break;
	case 16: oracle::optimizedDecodeLoops<uint64, 2, enc, comp>(ld, data); break;
	}
}

void oracle_copy(texld_t* ld, uint8_t* data, uint32_t bytes, int compressed, int encode)
{
	if (encode)
		compressed ? copy<true, true>(ld, data, bytes) : copy<true, false>(ld, data, bytes);
	else
		compressed ? copy<false, true>(ld, data, bytes) : copy<false, false>(ld, data, bytes);
}

void oracle_readback(texld_t* ld, uint32_t format, uint32_t tileMode, uint8_t* linear, uint32_t pitch)
{
	oracle::oracle_readback_body(ld, (Latte::E_GX2SURFFMT)format, (Latte::E_HWTILEMODE)tileMode, linear, pitch);
}
