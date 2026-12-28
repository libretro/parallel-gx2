// The old attribute sizes, alignments and fetch shader program hash
// (oracle_fmt.inc, from FetchShader.cpp) in namespace oracle over the core's
// precompiled header, and a flat call into them for fetch_fmt_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "oracle.h"

namespace oracle
{
#include "oracle_fmt.inc"
}

uint32_t oracle_size(uint32_t format)
{
	return oracle::LatteShaderRecompiler_getAttributeSize((Latte::E_HWFMT)format);
}

uint32_t oracle_alignment(uint32_t format)
{
	return oracle::LatteShaderRecompiler_getAttributeAlignment((Latte::E_HWFMT)format);
}

uint64_t oracle_hash(void* program, uint32_t size)
{
	return oracle::CalculateCacheHash(program, size);
}
