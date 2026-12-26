// The old title arguments (oracle_args.inc, from coreinit_Init.cpp: the
// block, _AddArg, _GetArgLength and CafeInit up to its registers) in
// namespace oracle over the core's precompiled header, the block put where
// the test says, and a flat call into it for args_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	template<typename... T>
	bool cemuLog_logDebug(T&&...) { return false; }
	inline void cemu_assert_debug(bool) {}
	inline uint32 memory_getVirtualOffsetFromPointer(void* p) { return (uint32)((uint8*)p - memory_base); }
#include "oracle_args.inc"
}

void oracle_build(uint8_t* base, uint32_t addr, const char* path, const char* argstr)
{
	memory_base = base;
	oracle::_coreinitInfo = (oracle::coreinitInit_t*)(base + addr);
	memset(oracle::_coreinitInfo, 0, sizeof(oracle::coreinitInit_t));
	oracle::oracle_cafe_init(path, argstr);
}
