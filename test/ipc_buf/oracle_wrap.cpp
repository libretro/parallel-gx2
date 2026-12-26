// The old IPC buffer pool (oracle_ipcbuf.*, from coreinit_IPCBuf.*) in
// namespace oracle over the core's precompiled header, with its mutex
// stood in for and its asserts - which stopped the process - thrown out of
// the call and noted, and flat calls into it by guest address for
// ipcbuf_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;
bool oracle_stopped;

#undef assert_dbg
struct oracle_stop {};
#define assert_dbg() throw oracle_stop()

namespace oracle
{
	namespace coreinit
	{
		struct OSMutex
		{
			uint8 bytes[0x2C];
		};
		inline void OSInitMutexEx(OSMutex*, void*) {}
		inline void OSLockMutex(OSMutex*) {}
		inline void OSUnlockMutex(OSMutex*) {}
	}
	namespace coreinit
	{
#include "oracle_ipcbuf.h"
	}
	namespace coreinit
	{
#include "oracle_ipcbuf.inc"
	}
}

using namespace oracle::coreinit;

uint32_t oracle_create(uint32_t area, uint32_t size, uint32_t entry_size, uint32_t ukn, uint32_t* count)
{
	uint32be n = 0x12345678;
	IPCBufPool_t* p = nullptr;
	try
	{
		p = IPCBufPoolCreate(memory_base + area, size, entry_size, &n, ukn);
	}
	catch (oracle_stop&)
	{
		oracle_stopped = true;
	}
	*count = n;
	return p ? (uint32_t)((uint8*)p - memory_base) : 0;
}

uint32_t oracle_alloc(uint32_t pool, uint32_t size)
{
	uint8* e = nullptr;
	try
	{
		e = IPCBufPoolAllocate((IPCBufPool_t*)(memory_base + pool), size);
	}
	catch (oracle_stop&)
	{
		oracle_stopped = true;
	}
	return e ? (uint32_t)(e - memory_base) : 0;
}

int32_t oracle_free(uint32_t pool, uint32_t entry)
{
	try
	{
		return IPCBufPoolFree((IPCBufPool_t*)(memory_base + pool), memory_base + entry);
	}
	catch (oracle_stop&)
	{
		oracle_stopped = true;
	}
	return 0;
}
