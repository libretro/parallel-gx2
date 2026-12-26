// The old foreground bucket areas and copy data (oracle_fg.inc, from
// coreinit_FG.cpp) in namespace oracle over the core's precompiled header,
// the bucket at a guest address of the test's, and flat calls into them for
// fg_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;
static uint32_t s_bucket;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		bool OSGetForegroundBucket(MEMPTR<void>* offset, uint32be* size)
		{
			if (offset)
				*offset = { (MPTR)s_bucket };
			if (size)
				*size = 0x04000000;
			return true;
		}
	}
#include "oracle_fg.inc"
}

using namespace oracle::coreinit;

void oracle_set(uint8_t* base, uint32_t bucket)
{
	memory_base = base;
	s_bucket = bucket;
}

uint32_t oracle_area(uint32_t id)
{
	if (fgAddr == nullptr)
		OSGetForegroundBucket(&fgAddr, nullptr);
	MEMPTR<uint8> p = GetFGMemByArea(id);
	return p == nullptr ? 0xFFFFFFFFu : p.GetMPTR() - s_bucket;
}

void oracle_init() { InitForegroundBucket(); }
void oracle_clear() { __OSClearCopyData(); }
uint32_t oracle_size() { return __OSGetCopyDataSize(); }
bool oracle_append(const uint8_t* data, int32_t len) { return __OSAppendCopyData((uint8*)data, len); }
bool oracle_resize(int32_t len) { return __OSResizeCopyData(len); }
