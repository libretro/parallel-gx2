// The old guest atomics (oracle_atomic.inc, from coreinit_Atomic.cpp) in
// namespace oracle over the core's precompiled header, and flat calls into
// them for atomic_test.cpp
#include "Common/precompiled.h"
#include <atomic>

#include "oracle.h"

uint8* memory_base;

namespace oracle
{
#include "oracle_atomic.inc"
}

typedef std::atomic<uint32be> A32;
typedef std::atomic<uint64be> A64;

uint32_t oracle_swap32(void* m, uint32_t v) { return oracle::OSSwapAtomic((A32*)m, v); }
bool oracle_cas32(void* m, uint32_t e, uint32_t v) { return oracle::OSCompareAndSwapAtomic((A32*)m, e, v); }
bool oracle_cas32ex(void* m, uint32_t e, uint32_t v, uint32_t* prev)
{
	uint32be p = 0;
	const bool r = oracle::OSCompareAndSwapAtomicEx((A32*)m, e, v, &p);
	*prev = p;
	return r;
}
uint32_t oracle_add32(void* m, uint32_t v) { return oracle::OSAddAtomic((A32*)m, v); }
uint64_t oracle_get64(void* m) { return oracle::OSGetAtomic64((A64*)m); }
uint64_t oracle_set64(void* m, uint64_t v) { return oracle::OSSetAtomic64((A64*)m, v); }
uint64_t oracle_swap64(void* m, uint64_t v) { return oracle::OSSwapAtomic64((A64*)m, v); }
uint64_t oracle_add64(void* m, uint64_t v) { return oracle::OSAddAtomic64((A64*)m, v); }
uint64_t oracle_and64(void* m, uint64_t v) { return oracle::OSAndAtomic64((A64*)m, v); }
uint64_t oracle_or64(void* m, uint64_t v) { return oracle::OSOrAtomic64((A64*)m, v); }
bool oracle_cas64(void* m, uint64_t e, uint64_t v) { return oracle::OSCompareAndSwapAtomic64((A64*)m, e, v); }
bool oracle_cas64ex(void* m, uint64_t e, uint64_t v, uint64_t* prev)
{
	uint64be p = 0;
	const bool r = oracle::OSCompareAndSwapAtomicEx64((A64*)m, e, v, &p);
	*prev = p;
	return r;
}
