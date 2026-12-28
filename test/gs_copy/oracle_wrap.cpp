// The old copy shader parse (oracle_gs.inc, from LatteGSCopyShaderParser.cpp)
// in namespace oracle over the core's precompiled header, its log stood in
// for, and a flat call into it for gs_copy_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/Latte/Core/LatteConst.h"
#include "Cafe/HW/Latte/Core/LatteShaderAssembly.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "oracle.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	template<typename... T>
	inline void cemuLog_log(T&&...) {}
#include "oracle_gs.inc"
}

bool oracle_parse(void* out, uint8_t* program, uint32_t size)
{
	return oracle::LatteGSCopyShaderParser_parse((LatteParsedGSCopyShader*)out, program, size);
}

bool oracle_export(void* parsed, uint32_t offset, uint32_t* type, uint32_t* param)
{
	return oracle::LatteGSCopyShaderParser_getExportTypeByOffset((LatteParsedGSCopyShader*)parsed, offset, type, param);
}
