#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM_FrmHeap.h"
#include "Cafe/OS/libs/coreinit/guest_heap.h"

// The frame heap's exports over guest_heap.c, under the heap's lock

namespace coreinit
{
	static uint32 _guestAddr(const void* p)
	{
		return MEMPTR<void>((void*)p).GetMPTR();
	}

	static void* _hostPtr(uint32 a)
	{
		return MEMPTR<void>(a).GetPtr();
	}

	static bool __FrmHeapDebug_IsValid(MEMHeapHandle frmHeap, const char* funcName)
	{
		if (!frmHeap)
		{
			cemuLog_log(LogType::APIErrors, "{}: Heap is nullptr", funcName);
			return false;
		}
		if (frmHeap->magic != MEMHeapMagic::FRAME_HEAP)
		{
			cemuLog_log(LogType::APIErrors, "{}: Heap has bad magic. Not initialized?", funcName);
			return false;
		}
		return true;
	}

	MEMHeapHandle MEMCreateFrmHeapEx(void* memStart, uint32 size, uint32 createFlags)
	{
		cemu_assert_debug(memStart);
		uint32 end = 0;
		const uint32 header = frmh_create(memory_base, _guestAddr(memStart), size, &end);
		if (!header)
			return nullptr;
		MEMHeapHandle frmHeap = (MEMHeapHandle)_hostPtr(header);
		MEMInitHeapBase(frmHeap, MEMHeapMagic::FRAME_HEAP, _hostPtr(header + FRMH_HEADER_SIZE), _hostPtr(end), createFlags);
		MEMHeapTable_Add(frmHeap);
		return frmHeap;
	}

	void* MEMDestroyFrmHeap(MEMHeapHandle frmHeap)
	{
		if (!__FrmHeapDebug_IsValid(frmHeap, "MEMDestroyFrmHeap"))
			return nullptr;
		MEMBaseDestroyHeap(frmHeap);
		MEMHeapTable_Remove(frmHeap);
		return frmHeap;
	}

	uint32 MEMGetAllocatableSizeForFrmHeapEx(MEMHeapHandle frmHeap, sint32 alignment)
	{
		if (!__FrmHeapDebug_IsValid(frmHeap, "MEMGetAllocatableSizeForFrmHeapEx"))
			return 0;
		frmHeap->AcquireLock();
		const uint32 size = frmh_allocatable(memory_base, _guestAddr(frmHeap), alignment);
		frmHeap->ReleaseLock();
		return size;
	}

	void* MEMiGetFreeStartForFrmHeap(MEMHeapHandle heap)
	{
		if (!__FrmHeapDebug_IsValid(heap, "MEMiGetFreeStartForFrmHeap"))
			return nullptr;
		return _hostPtr(frmh_free_start(memory_base, _guestAddr(heap)));
	}

	void* MEMiGetFreeEndForFrmHeap(MEMHeapHandle heap)
	{
		if (!__FrmHeapDebug_IsValid(heap, "MEMiGetFreeEndForFrmHeap"))
			return nullptr;
		return _hostPtr(frmh_free_end(memory_base, _guestAddr(heap)));
	}

	void* MEMAllocFromFrmHeapEx(MEMHeapHandle frmHeap, uint32 size, sint32 alignment)
	{
		if (!__FrmHeapDebug_IsValid(frmHeap, "MEMAllocFromFrmHeapEx"))
			return nullptr;
		frmHeap->AcquireLock();
		const uint32 mem = frmh_alloc(memory_base, _guestAddr(frmHeap), size, alignment);
		frmHeap->ReleaseLock();
		return _hostPtr(mem);
	}

	void MEMFreeToFrmHeap(MEMHeapHandle frmHeap, uint32 mode)
	{
		if (!__FrmHeapDebug_IsValid(frmHeap, "MEMFreeToFrmHeap"))
			return;
		frmHeap->AcquireLock();
		frmh_free(memory_base, _guestAddr(frmHeap), mode);
		frmHeap->ReleaseLock();
	}

	bool MEMRecordStateForFrmHeap(MEMHeapHandle frmHeap, uint32 id)
	{
		if (!__FrmHeapDebug_IsValid(frmHeap, "MEMRecordStateForFrmHeap"))
			return false;
		frmHeap->AcquireLock();
		const bool r = frmh_record(memory_base, _guestAddr(frmHeap), id);
		frmHeap->ReleaseLock();
		return r;
	}

	bool MEMFreeByStateToFrmHeap(MEMHeapHandle frmHeap, uint32 id)
	{
		if (!__FrmHeapDebug_IsValid(frmHeap, "MEMFreeByStateToFrmHeap"))
			return false;
		frmHeap->AcquireLock();
		const bool r = frmh_free_by_state(memory_base, _guestAddr(frmHeap), id);
		frmHeap->ReleaseLock();
		return r;
	}

	void InitializeMEMFrmHeap()
	{
		cafeExportRegister("coreinit", MEMCreateFrmHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMDestroyFrmHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetAllocatableSizeForFrmHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMiGetFreeStartForFrmHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMiGetFreeEndForFrmHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMAllocFromFrmHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMFreeToFrmHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMRecordStateForFrmHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMFreeByStateToFrmHeap, LogType::CoreinitMem);
	}
}
