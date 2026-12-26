// The old __tls_get_addr (oracle_tls.inc, from coreinit_GHS.cpp) in
// namespace oracle over the core's precompiled header, with the thread,
// the loader and the system area stood in for and its asserts - which
// stopped the process - thrown out of the call and noted, and a flat call
// into it for ghs_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;
bool oracle_stopped;

struct oracle_stop {};
#undef assert_dbg
#define assert_dbg() throw oracle_stop()

namespace oracle
{
	struct OSThread_t
	{
		uint16 numAllocatedTLSBlocks;
		sint16 tlsStatus;
		MPTR tlsBlocksMPTR;
	};
	static OSThread_t* s_thread;
	inline void cemu_assert(bool c) { if (!c) throw oracle_stop(); }
	inline uint8* memory_getPointerFromVirtualOffset(uint32 a) { return memory_base + a; }
	inline uint8* memory_getPointerFromVirtualOffsetAllowNull(uint32 a) { return a ? memory_base + a : nullptr; }
	inline uint32 RPLLoader_GetMaxTLSModuleIndex() { return oracle_max_module; }
	inline bool RPLLoader_GetTLSDataByTLSIndex(sint16 m, uint8** data, sint32* size)
	{
		const uint8_t* d;
		uint32_t s;
		if (!oracle_section(m, &d, &s))
			return false;
		*data = (uint8*)d;
		*size = (sint32)s;
		return true;
	}
	inline MPTR coreinit_allocFromSysArea(uint32 size, uint32 align) { return oracle_alloc(size, align); }
	namespace coreinit
	{
		inline OSThread_t* OSGetCurrentThread() { return s_thread; }
#include "oracle_tls.inc"
	}
}

uint32_t oracle_tls_get_addr(uint8_t* thread, uint32_t module, uint32_t offset)
{
	// the thread's count and table as the C reads them
	oracle::s_thread = (oracle::OSThread_t*)thread;
	oracle::coreinit::TLS_Index index;
	index.ukn00 = 0;
	index.tlsModuleIndex = _swapEndianU16((uint16)module);
	index.ukn04 = _swapEndianU32(offset);
	try
	{
		void* p = oracle::coreinit::__tls_get_addr(&index);
		return p ? (uint32_t)((uint8*)p - memory_base) : 0;
	}
	catch (oracle_stop&)
	{
		oracle_stopped = true;
	}
	return 0;
}
