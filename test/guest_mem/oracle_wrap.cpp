// The old cache-line calls, range check and copies (oracle_mem.inc, from
// coreinit_Memory.cpp) in namespace oracle over the core's precompiled
// header, the buffer cache's flush stood in for to keep what it is told,
// and flat calls into them by guest address for mem_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;
static uint32_t s_flush_addr, s_flush_size;
static unsigned s_flushes;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		inline void LatteBufferCache_notifyDCFlush(MPTR addr, uint32 size)
		{
			s_flush_addr = addr;
			s_flush_size = size;
			s_flushes++;
		}
		inline uint8* memory_getPointerFromVirtualOffset(uint32 a) { return memory_base + a; }
		inline void cemu_assert_debug(bool) {}
#include "oracle_mem.inc"
	}
}

using namespace oracle::coreinit;

void oracle_set_base(uint8_t* base) { memory_base = base; }

unsigned oracle_flushed(uint32_t* addr, uint32_t* size)
{
	unsigned n = s_flushes;
	*addr = s_flush_addr;
	*size = s_flush_size;
	s_flushes = 0;
	return n;
}

void oracle_flush(uint32_t addr, uint32_t size) { DCFlushRange(addr, size); }
void oracle_zero(uint32_t addr, uint32_t size) { DCZeroRange(addr, size); }
bool oracle_dc_valid(uint32_t start, uint32_t range) { return OSIsAddressRangeDCValid(start, range); }
void oracle_memcpy(uint32_t dst, uint32_t src, uint32_t size) { coreinit_memcpy(MEMPTR<void>(dst), MEMPTR<void>(src), size); }
void oracle_memmove(uint32_t dst, uint32_t src, uint32_t size) { coreinit_memmove(MEMPTR<void>(dst), memory_base + src, size); }
void oracle_block_move(uint32_t dst, uint32_t src, uint32_t size, bool flush) { OSBlockMove(MEMPTR<void>(dst), MEMPTR<void>(src), size, flush); }
void oracle_block_set(uint32_t dst, uint32_t value, uint32_t size) { OSBlockSet(MEMPTR<void>(dst), value, size); }
void oracle_memset(uint32_t dst, uint32_t value, uint32_t size) { coreinit_memset(memory_base + dst, value, size); }
