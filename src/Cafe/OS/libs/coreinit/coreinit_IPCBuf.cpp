#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "coreinit_IPCBuf.h"
#include "ipc_buf.h"

// The IPC buffer pool's exports over ipc_buf.c, under the pool's mutex

namespace coreinit
{
	static_assert(offsetof(IPCBufPool_t, mutex) == IPCBUF_MUTEX && sizeof(IPCBufPool_t) == IPCBUF_HEADER_SIZE);

	static uint32 _guestAddr(const void* p)
	{
		return MEMPTR<void>((void*)p).GetMPTR();
	}

	IPCBufPool_t* IPCBufPoolCreate(uint8* bufferArea, uint32 bufferSize, uint32 entrySize, uint32be* entryCountOutput, uint32 uknR7)
	{
		uint32 count = 0;
		const uint32 pool = ipcbuf_create(memory_base, _guestAddr(bufferArea), bufferSize, entrySize, uknR7, &count);
		if (entryCountOutput)
			*entryCountOutput = count;
		if (!pool)
			return nullptr;
		IPCBufPool_t* ipcBufPool = (IPCBufPool_t*)MEMPTR<void>(pool).GetPtr();
		OSInitMutexEx(&ipcBufPool->mutex, NULL);
		return ipcBufPool;
	}

	uint8* IPCBufPoolAllocate(IPCBufPool_t* ipcBufPool, uint32 size)
	{
		if (!ipcBufPool)
			return nullptr;
		OSLockMutex(&ipcBufPool->mutex);
		const uint32 entry = ipcbuf_alloc(memory_base, _guestAddr(ipcBufPool), size);
		OSUnlockMutex(&ipcBufPool->mutex);
		return (uint8*)MEMPTR<void>(entry).GetPtr();
	}

	sint32 IPCBufPoolFree(IPCBufPool_t* ipcBufPool, uint8* entry)
	{
		if (!ipcBufPool)
			return -4;
		OSLockMutex(&ipcBufPool->mutex);
		const sint32 res = ipcbuf_free(memory_base, _guestAddr(ipcBufPool), _guestAddr(entry));
		OSUnlockMutex(&ipcBufPool->mutex);
		return res;
	}

	void InitializeIPCBuf()
	{
		cafeExportRegister("coreinit", IPCBufPoolCreate, LogType::Placeholder);
		cafeExportRegister("coreinit", IPCBufPoolAllocate, LogType::Placeholder);
		cafeExportRegister("coreinit", IPCBufPoolFree, LogType::Placeholder);
	}
}
