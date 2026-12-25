#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM_UnitHeap.h"
#include "Cafe/OS/libs/coreinit/coreinit_Spinlock.h"
#include "Cafe/OS/libs/coreinit/guest_heap.h"

// The unit heap's exports over guest_heap.c, under the heap's lock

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

	static bool _MEMUnitHeap_IsValidHeap(MEMHeapHandle heap)
	{
		return heap != MEM_HEAP_INVALID_HANDLE && heap->magic == MEMHeapMagic::UNIT_HEAP;
	}

	MEMHeapBase* MEMCreateUnitHeapEx(void* memStart, uint32 heapSize, uint32 blockSize, uint32 alignment, uint32 createFlags)
	{
		cemu_assert_debug(memStart != nullptr);
		cemu_assert_debug(alignment % MIN_ALIGNMENT == 0);
		cemu_assert_debug(MIN_ALIGNMENT <= alignment && alignment <= 32);
		uint32 start = 0, end = 0;
		const uint32 header = unith_create(memory_base, _guestAddr(memStart), heapSize, blockSize, alignment, &start, &end);
		if (!header)
			return nullptr;
		MEMHeapHandle heap = (MEMHeapHandle)_hostPtr(header);
		MEMInitHeapBase(heap, MEMHeapMagic::UNIT_HEAP, _hostPtr(start), _hostPtr(end), createFlags);
		MEMHeapTable_Add(heap);
		return heap;
	}

	void* MEMDestroyUnitHeap(MEMHeapHandle heap)
	{
		if (!_MEMUnitHeap_IsValidHeap(heap))
			return nullptr;
		MEMBaseDestroyHeap(heap);
		MEMHeapTable_Remove(heap);
		return heap;
	}

	uint32 MEMCalcHeapSizeForUnitHeap(uint32 blockSize, uint32 blockCount, uint32 alignment)
	{
		return unith_calc_size(blockSize, blockCount, alignment);
	}

	uint32 MEMCountFreeBlockForUnitHeap(MEMHeapHandle heap)
	{
		if (!_MEMUnitHeap_IsValidHeap(heap))
			return 0;
		heap->AcquireLock();
		const uint32 n = unith_count_free(memory_base, _guestAddr(heap));
		heap->ReleaseLock();
		return n;
	}

	void* MEMAllocFromUnitHeap(MEMHeapHandle heap)
	{
		if (!_MEMUnitHeap_IsValidHeap(heap))
			return nullptr;
		heap->AcquireLock();
		const uint32 mem = unith_alloc(memory_base, _guestAddr(heap),
			heap->HasOptionFill() ? MEMGetFillValForHeap(HEAP_FILL_TYPE::ON_ALLOC) : 0);
		heap->ReleaseLock();
		return _hostPtr(mem);
	}

	void MEMFreeToUnitHeap(MEMHeapHandle heap, void* mem)
	{
		if (!_MEMUnitHeap_IsValidHeap(heap) || !mem)
			return;
		heap->AcquireLock();
		cemu_assert_debug(mem >= heap->heapStart.GetPtr() && mem < heap->heapEnd.GetPtr());
		unith_free(memory_base, _guestAddr(heap), _guestAddr(mem),
			heap->HasOptionFill() ? MEMGetFillValForHeap(HEAP_FILL_TYPE::ON_FREE) : 0);
		heap->ReleaseLock();
	}

	void InitializeMEMUnitHeap()
	{
		cafeExportRegister("coreinit", MEMCreateUnitHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMDestroyUnitHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMCalcHeapSizeForUnitHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMCountFreeBlockForUnitHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMAllocFromUnitHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMFreeToUnitHeap, LogType::CoreinitMem);
	}
}
