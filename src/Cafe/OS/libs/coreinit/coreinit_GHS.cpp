#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_GHS.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "Cafe/OS/RPL/rpl.h"
#include "Cafe/OS/libs/coreinit/coreinit_Scheduler.h"
#include "os_claims.h"
#include "ghs_rt.h"

// MinGW's CRT spells its own stdin/stdout/stderr table as
// "#define _iob __iob_func()", which turns the GHS runtime's unrelated _iob
// member below into a function call. The guest's table is what this file is
// about, so the host's name has to go.
#ifdef _iob
#undef _iob
#endif

namespace coreinit
{
	struct iobbuf
	{
		uint32be ukn00; // lock index?
		uint32be ukn04; // ?
		uint32be ukn08; // ?
		uint32be flags; // permissions and channel
	};

	static_assert(sizeof(iobbuf) == GHS_IOB_SIZE);

	struct GHSAccessibleData
	{
		iobbuf _iob[GHS_FOPEN_MAX];
		MPTR _iob_lock[GHS_FOPEN_MAX];
		uint16be __gh_FOPEN_MAX;
		MEMPTR<void> ghs_environ;
		uint32 ghs_Errno; // exposed as 'errno' data export
	};

	SysAllocator<GHSAccessibleData> g_ghs_data;

	struct ghs_flock
	{
		uint32be mutexIndex;
	};

	void __ghs_flock_create(ghs_flock* flock);
	ghs_flock* __ghs_flock_ptr(iobbuf* iob);

	// the C runtime's lock: a guest mutex, held by the guest thread - which
	// may move between host threads, and share one with others - not the host
	SysAllocator<coreinit::OSMutex> g_ghsMutex;

	SysAllocator<coreinit::OSMutex, GHS_FOPEN_MAX> _flockMutexArray;
	retro_atomic_int_t _flockMutexMask[GHS_FOPEN_MAX]; // 1 if the mutex in _flockMutexArray is reserved

	void PrepareGHSRuntime()
	{
		g_ghs_data->ghs_environ = nullptr;
		g_ghs_data->__gh_FOPEN_MAX = GHS_FOPEN_MAX;
		g_ghs_data->ghs_Errno = 0;

		for (sint32 i = 0; i < GHS_FOPEN_MAX; i++)
			retro_atomic_int_init(&_flockMutexMask[i], 0);
		coreinit::OSInitMutex(g_ghsMutex.GetPtr());
		// init stdin/stdout/stderr
		ghs_iob_init(memory_base, memory_getVirtualOffsetFromPointer(g_ghs_data->_iob));
		__ghs_flock_create(__ghs_flock_ptr(g_ghs_data->_iob + 0));
		__ghs_flock_create(__ghs_flock_ptr(g_ghs_data->_iob + 1));
		__ghs_flock_create(__ghs_flock_ptr(g_ghs_data->_iob + 2));

		osLib_addVirtualPointer("coreinit", "__gh_FOPEN_MAX", memory_getVirtualOffsetFromPointer(&g_ghs_data->__gh_FOPEN_MAX));
		osLib_addVirtualPointer("coreinit", "_iob", memory_getVirtualOffsetFromPointer(g_ghs_data->_iob));
		osLib_addVirtualPointer("coreinit", "environ", memory_getVirtualOffsetFromPointer(&g_ghs_data->ghs_environ));
		osLib_addVirtualPointer("coreinit", "errno", memory_getVirtualOffsetFromPointer(&g_ghs_data->ghs_Errno));
	}

	void __ghs_flock_create(ghs_flock* flock)
	{
		// reserve the first free mutex
		sint32 mutexIndex = os_claim_first(_flockMutexMask, GHS_FOPEN_MAX);
		if (mutexIndex == -1)
		{
			// one past the table: locking it does nothing
			cemuLog_log(LogType::Force, "__ghs_flock_create(): No flock available");
			flock->mutexIndex = GHS_FOPEN_MAX;
			return;
		}
		coreinit::OSInitMutexEx(_flockMutexArray.GetPtr() + mutexIndex, NULL);
		// update flock to point to the reserved mutex
		flock->mutexIndex = mutexIndex;
	}

	void __ghs_flock_destroy(uint32 index)
	{
		cemu_assert_debug(index > 2); // stdin/stdout/stderr should never be released?
		if (index >= GHS_FOPEN_MAX)
			return;
		const bool wasReserved = os_claim_release(_flockMutexMask, GHS_FOPEN_MAX, (int)index);
		cemu_assert_debug(wasReserved);
		(void)wasReserved;
	}

	ghs_flock* __ghs_flock_ptr(iobbuf* iob)
	{
		const uint32 slot = ghs_flock_slot(memory_getVirtualOffsetFromPointer(g_ghs_data->_iob),
			memory_getVirtualOffsetFromPointer(g_ghs_data->_iob_lock), MEMPTR<void>(iob).GetMPTR());
		return (ghs_flock*)memory_getPointerFromVirtualOffset(slot);
	}

	void __ghs_flock_file(uint32 index)
	{
		if (index < GHS_FOPEN_MAX)
			OSLockMutex(_flockMutexArray.GetPtr() + index);
	}

	void __ghs_funlock_file(uint32 index)
	{
		if (index < GHS_FOPEN_MAX)
			OSUnlockMutex(_flockMutexArray.GetPtr() + index);
	}

	void __ghsLock()
	{
		// as OSLockMutex, but not a point where the thread may be cancelled
		__OSLockScheduler();
		OSLockMutexInternal(g_ghsMutex.GetPtr());
		__OSUnlockScheduler();
	}

	void __ghsUnlock()
	{
		OSUnlockMutex(g_ghsMutex.GetPtr());
	}

	void* __get_eh_init_block()
	{
		return nullptr;
	}

	void* __get_eh_globals()
	{
		OSThread_t* currentThread = coreinit::OSGetCurrentThread();
		return currentThread->crt.eh_globals.GetPtr();
	}

	void* __get_eh_mem_manage()
	{
		OSThread_t* currentThread = coreinit::OSGetCurrentThread();
		return &currentThread->crt.eh_mem_manage;
	}

	sint32be* __gh_errno_ptr()
	{
		OSThread_t* currentThread = coreinit::OSGetCurrentThread();
		return &currentThread->context.ghs_errno;
	}

	void __gh_set_errno(sint32 errNo)
	{
		*__gh_errno_ptr() = errNo;
	}

	sint32 __gh_get_errno()
	{
		return *__gh_errno_ptr();
	}

	void* __get_eh_store_globals()
	{
		OSThread_t* currentThread = coreinit::OSGetCurrentThread();
		return &currentThread->crt.eh_store_globals;
	}

	void* __get_eh_store_globals_tdeh()
	{
		OSThread_t* currentThread = coreinit::OSGetCurrentThread();
		return &currentThread->crt.eh_store_globals_tdeh;
	}

	struct ghs_mtx_t
	{
		MEMPTR<coreinit::OSMutex> mutexPtr;
	};

	void __ghs_mtx_init(ghs_mtx_t* mtx)
	{
		mtx->mutexPtr = (coreinit::OSMutex*)coreinit::_weak_MEMAllocFromDefaultHeapEx(ppcsizeof<coreinit::OSMutex>(), 8);
		coreinit::OSInitMutex(mtx->mutexPtr.GetPtr());
	}

	void __ghs_mtx_dst(ghs_mtx_t* mtx)
	{
		coreinit::_weak_MEMFreeToDefaultHeap(mtx->mutexPtr.GetPtr());
		mtx->mutexPtr = nullptr;
	}

	void __ghs_mtx_lock(ghs_mtx_t* mtx)
	{
		coreinit::OSLockMutex(mtx->mutexPtr.GetPtr());
	}

	void __ghs_mtx_unlock(ghs_mtx_t* mtx)
	{
		coreinit::OSUnlockMutex(mtx->mutexPtr.GetPtr());
	}

	struct TLS_Index
	{
		uint16 ukn00;
		uint16 tlsModuleIndex;
		MPTR   ukn04;
	};

	static uint32 _tlsAlloc(void*, uint32 size, uint32 align)
	{
		return coreinit_allocFromSysArea(size, align);
	}

	static bool _tlsSection(void*, uint32 module, const uint8_t** data, uint32* size)
	{
		uint8* tlsData = nullptr;
		sint32 tlsSize = 0;
		if (!RPLLoader_GetTLSDataByTLSIndex((sint16)module, &tlsData, &tlsSize) || tlsSize <= 0)
			return false;
		*data = tlsData;
		*size = (uint32)tlsSize;
		return true;
	}

	// the thread's table of TLS blocks over ghs_rt.c
	void* __tls_get_addr(TLS_Index* tlsIndex)
	{
		OSThread_t* currentThread = coreinit::OSGetCurrentThread();
		ghs_tls_env_t env;
		env.alloc = _tlsAlloc;
		env.section = _tlsSection;
		env.user = nullptr;
		env.max_module = RPLLoader_GetMaxTLSModuleIndex();
		const uint32 addr = ghs_tls_get_addr(memory_base, (uint8_t*)&currentThread->numAllocatedTLSBlocks,
			(uint8_t*)&currentThread->tlsBlocksMPTR, _swapEndianU16(tlsIndex->tlsModuleIndex), _swapEndianU32(tlsIndex->ukn04), &env);
		if (!addr)
			cemuLog_log(LogType::Force, "__tls_get_addr(): No TLS data for module {}", _swapEndianU16(tlsIndex->tlsModuleIndex));
		return memory_getPointerFromVirtualOffsetAllowNull(addr);
	}

	void InitializeGHS()
	{
		cafeExportRegister("coreinit", __ghs_flock_create, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghs_flock_destroy, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghs_flock_ptr, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghs_flock_file, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghs_funlock_file, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghsLock, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghsUnlock, LogType::Placeholder);

		cafeExportRegister("coreinit", __get_eh_init_block, LogType::Placeholder);
		cafeExportRegister("coreinit", __get_eh_globals, LogType::Placeholder);
		cafeExportRegister("coreinit", __get_eh_mem_manage, LogType::Placeholder);
		cafeExportRegister("coreinit", __gh_errno_ptr, LogType::Placeholder);
		cafeExportRegister("coreinit", __gh_set_errno, LogType::Placeholder);
		cafeExportRegister("coreinit", __gh_get_errno, LogType::Placeholder);
		cafeExportRegister("coreinit", __get_eh_store_globals, LogType::Placeholder);
		cafeExportRegister("coreinit", __get_eh_store_globals_tdeh, LogType::Placeholder);

		cafeExportRegister("coreinit", __ghs_mtx_init, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghs_mtx_dst, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghs_mtx_lock, LogType::Placeholder);
		cafeExportRegister("coreinit", __ghs_mtx_unlock, LogType::Placeholder);

		cafeExportRegister("coreinit", __tls_get_addr, LogType::Placeholder);
	}
};
