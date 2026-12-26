// The old code generation area (oracle_codegen.inc, from
// coreinit_CodeGen.cpp) in namespace oracle over the core's precompiled
// header, with the loader, the recompiler, the PPC registers and memory
// stood in for and its asserts - which stopped the process - thrown out of
// the call and noted, and flat calls into it for codegen_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;
bool oracle_stopped;

struct oracle_stop {};
#undef assert_dbg
#define assert_dbg() throw oracle_stop()

namespace oracle
{
	struct PPCInterpreter_t
	{
		uint32 gpr[32];
	};
	inline void osLib_returnFromFunction(PPCInterpreter_t* hCPU, uint32 v) { hCPU->gpr[3] = v; }
	inline uint8* memory_getPointerFromVirtualOffset(uint32 a) { return memory_base + a; }
	inline uint32 memory_getVirtualOffsetFromPointer(void* p) { return (uint32)((uint8*)p - memory_base); }
	inline MPTR RPLLoader_AllocateCodeSpace(uint32, uint32) { return oracle_code_space; }
	inline void PPCRecompiler_invalidateRange(uint32 start, uint32 end) { oracle_invalidated(start, end); }
	inline void cemu_assert_debug(bool) {}
	namespace coreinit
	{
		void codeGenHandleICBI(uint32 ea);
#include "oracle_codegen.inc"
	}
}

using namespace oracle::coreinit;

void oracle_range(uint32_t* start, uint32_t* size)
{
	betype<uint32> s, n;
	OSGetCodegenVirtAddrRange(&s, &n);
	*start = s;
	*size = n;
}

void oracle_ic_invalidate(uint32_t start, uint32_t size) { ICInvalidateRange(start, size); }
void oracle_icbi(uint32_t ea) { codeGenHandleICBI(ea); }

void oracle_copy(uint32_t dest, uint32_t src, uint32_t size)
{
	oracle::PPCInterpreter_t h = {};
	h.gpr[3] = dest;
	h.gpr[4] = src;
	h.gpr[5] = size;
	try
	{
		coreinitExport_OSCodegenCopy(&h);
	}
	catch (oracle_stop&)
	{
		oracle_stopped = true;
	}
}
