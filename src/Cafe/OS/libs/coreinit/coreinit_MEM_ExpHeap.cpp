#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/HW/Espresso/PPCCallback.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM_ExpHeap.h"
#include "Cafe/OS/libs/coreinit/guest_heap.h"

// The expanded heap's exports over guest_heap.c, under the heap's lock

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

	static uint32 _fill(MEMHeapHandle heap, HEAP_FILL_TYPE type)
	{
		return heap->HasOptionFill() ? MEMGetFillValForHeap(type) : 0;
	}

	static void IsValidExpHeapHandle_(MEMHeapHandle heap)
	{
		cemu_assert_debug(heap != MEM_HEAP_INVALID_HANDLE);
		cemu_assert_debug(heap->magic == coreinit::MEMHeapMagic::EXP_HEAP);
	}

	MEMHeapHandle MEMCreateExpHeapEx(void* startAddress, uint32 size, uint32 createFlags)
	{
		uint32 end = 0;
		const uint32 header = exph_create(memory_base, _guestAddr(startAddress), size, &end);
		if (!header)
			return MEM_HEAP_INVALID_HANDLE;
		MEMHeapHandle heap = (MEMHeapHandle)_hostPtr(header);
		MEMInitHeapBase(heap, MEMHeapMagic::EXP_HEAP, _hostPtr(header + EXPH_HEADER_SIZE), _hostPtr(end), createFlags);
		MEMHeapTable_Add(heap);
		return heap;
	}

	MEMHeapHandle MEMCreateExpHeap(void* startAddress, uint32 size)
	{
		return MEMCreateExpHeapEx(startAddress, size, MEM_HEAP_OPTION_NONE);
	}

	void* MEMDestroyExpHeap(MEMHeapHandle heap)
	{
		IsValidExpHeapHandle_(heap);
		MEMBaseDestroyHeap(heap);
		MEMHeapTable_Remove(heap);
		return heap;
	}

	void* MEMAllocFromExpHeapEx(MEMHeapHandle heap, uint32 size, sint32 alignment)
	{
		IsValidExpHeapHandle_(heap);
		if (alignment == 0)
		{
			// a guaranteed crash on the console
			cemuLog_log(LogType::Force, "MEMAllocFromExpHeapEx(): Alignment 0 not allowed");
			return nullptr;
		}
		heap->AcquireLock();
		const uint32 mem = exph_alloc(memory_base, _guestAddr(heap), size, alignment, _fill(heap, HEAP_FILL_TYPE::ON_ALLOC));
		heap->ReleaseLock();
		return _hostPtr(mem);
	}

	void* MEMAllocFromExpHeap(MEMHeapHandle heap, uint32 size)
	{
		return MEMAllocFromExpHeapEx(heap, size, MEM_HEAP_DEFAULT_ALIGNMENT);
	}

	void MEMFreeToExpHeap(MEMHeapHandle heap, void* mem)
	{
		IsValidExpHeapHandle_(heap);
		if (!mem)
			return;
		heap->AcquireLock();
		cemu_assert_debug((uintptr_t)heap->heapStart.GetPtr() <= (uintptr_t)mem && (uintptr_t)mem < (uintptr_t)heap->heapEnd.GetPtr());
		exph_free(memory_base, _guestAddr(heap), _guestAddr(mem), _fill(heap, HEAP_FILL_TYPE::ON_FREE));
		heap->ReleaseLock();
	}

	uint16 MEMSetAllocModeForExpHeap(MEMHeapHandle heap, uint16 mode)
	{
		IsValidExpHeapHandle_(heap);
		heap->AcquireLock();
		const uint16 oldMode = exph_set_mode(memory_base, _guestAddr(heap), mode);
		heap->ReleaseLock();
		return oldMode;
	}

	uint16 MEMGetAllocModeForExpHeap(MEMHeapHandle heap)
	{
		IsValidExpHeapHandle_(heap);
		heap->AcquireLock();
		const uint16 mode = exph_get_mode(memory_base, _guestAddr(heap));
		heap->ReleaseLock();
		return mode;
	}

	uint32 MEMAdjustExpHeap(MEMHeapHandle heap)
	{
		IsValidExpHeapHandle_(heap);
		heap->AcquireLock();
		const uint32 newSize = exph_adjust(memory_base, _guestAddr(heap));
		heap->ReleaseLock();
		return newSize;
	}

	uint32 MEMResizeForMBlockExpHeap(MEMHeapHandle heap, void* memBlock, uint32 size)
	{
		IsValidExpHeapHandle_(heap);
		cemu_assert_debug(memBlock != nullptr);
		if (!memBlock)
			return 0;
		heap->AcquireLock();
		const uint32 newSize = exph_resize(memory_base, _guestAddr(heap), _guestAddr(memBlock), size,
			_fill(heap, HEAP_FILL_TYPE::ON_ALLOC), _fill(heap, HEAP_FILL_TYPE::ON_FREE));
		heap->ReleaseLock();
		return newSize;
	}

	uint32 MEMGetTotalFreeSizeForExpHeap(MEMHeapHandle heap)
	{
		IsValidExpHeapHandle_(heap);
		heap->AcquireLock();
		const uint32 freeSize = exph_total_free(memory_base, _guestAddr(heap));
		heap->ReleaseLock();
		return freeSize;
	}

	uint32 MEMGetAllocatableSizeForExpHeapEx(MEMHeapHandle heap, sint32 alignment)
	{
		IsValidExpHeapHandle_(heap);
		cemu_assert_debug((alignment & 3) == 0);
		heap->AcquireLock();
		const uint32 size = exph_allocatable(memory_base, _guestAddr(heap), alignment);
		heap->ReleaseLock();
		return size;
	}

	uint32 MEMGetAllocatableSizeForExpHeap(MEMHeapHandle heap)
	{
		return MEMGetAllocatableSizeForExpHeapEx(heap, MEM_HEAP_DEFAULT_ALIGNMENT);
	}

	uint16 MEMSetGroupIDForExpHeap(MEMHeapHandle heap, uint16 groupId)
	{
		IsValidExpHeapHandle_(heap);
		heap->AcquireLock();
		const uint16 oldGroupId = exph_set_group(memory_base, _guestAddr(heap), groupId);
		heap->ReleaseLock();
		return oldGroupId;
	}

	uint16 MEMGetGroupIDForExpHeap(MEMHeapHandle heap)
	{
		IsValidExpHeapHandle_(heap);
		heap->AcquireLock();
		const uint16 groupId = exph_get_group(memory_base, _guestAddr(heap));
		heap->ReleaseLock();
		return groupId;
	}

	void MEMVisitAllocatedForExpHeap(MEMHeapHandle heap, MPTR visitor, uint32 userParam)
	{
		IsValidExpHeapHandle_(heap);
		cemu_assert_debug(visitor != MPTR_NULL);
		heap->AcquireLock();
		const uint32 heapAddr = _guestAddr(heap);
		for (uint32 mem = exph_first_used(memory_base, heapAddr); mem; mem = exph_next_used(memory_base, mem))
			PPCCoreCallback(visitor, mem, heapAddr, userParam);
		heap->ReleaseLock();
	}

	uint32 MEMGetSizeForMBlockExpHeap(void* memBlock)
	{
		return exph_block_size(memory_base, _guestAddr(memBlock));
	}

	uint16 MEMGetGroupIDForMBlockExpHeap(void* memBlock)
	{
		return exph_block_group(memory_base, _guestAddr(memBlock));
	}

	uint16 MEMGetAllocDirForMBlockExpHeap(void* memBlock)
	{
		return exph_block_dir(memory_base, _guestAddr(memBlock));
	}

	bool MEMCheckExpHeap(MEMHeapHandle heap, uint32 options)
	{
		return heap != MEM_HEAP_INVALID_HANDLE && heap->magic == coreinit::MEMHeapMagic::EXP_HEAP;
	}

	bool MEMCheckForMBlockExpHeap(void* memBlock, MEMHeapHandle heap, uint32 options)
	{
		return true;
	}

	void _DefaultAllocatorForExpHeap_Alloc(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamMEMPTR(allocator, MEMAllocator, 0);
		ppcDefineParamU32(size, 1);
		MEMPTR<void> result = MEMAllocFromExpHeapEx((MEMHeapHandle)allocator->heap.GetPtr(), size, (uint32)allocator->param1);
		osLib_returnFromFunction(hCPU, result.GetMPTR());
	}

	void _DefaultAllocatorForExpHeap_Free(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamMEMPTR(allocator, MEMAllocator, 0);
		ppcDefineParamMEMPTR(mem, void, 1);
		MEMFreeToExpHeap((MEMHeapHandle)allocator->heap.GetPtr(), mem);
		osLib_returnFromFunction(hCPU, 0);
	}

	SysAllocator<MEMAllocatorFunc> gExpHeapDefaultAllocator;

	void MEMInitAllocatorForExpHeap(MEMAllocator* allocator, MEMHeapHandle heap, sint32 alignment)
	{
		allocator->func = gExpHeapDefaultAllocator.GetPtr();
		gExpHeapDefaultAllocator->funcAlloc = PPCInterpreter_makeCallableExportDepr(_DefaultAllocatorForExpHeap_Alloc);
		gExpHeapDefaultAllocator->funcFree = PPCInterpreter_makeCallableExportDepr(_DefaultAllocatorForExpHeap_Free);
		allocator->heap = heap;
		allocator->param1 = alignment;
		allocator->param2 = 0;
	}

	void expheap_load()
	{
		cafeExportRegister("coreinit", MEMCreateExpHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMDestroyExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMAllocFromExpHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMFreeToExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMSetAllocModeForExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetAllocModeForExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMAdjustExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMResizeForMBlockExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetTotalFreeSizeForExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetAllocatableSizeForExpHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMSetGroupIDForExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetGroupIDForExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMVisitAllocatedForExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetSizeForMBlockExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetGroupIDForMBlockExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetAllocDirForMBlockExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMCheckExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMCheckForMBlockExpHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMInitAllocatorForExpHeap, LogType::CoreinitMem);
	}
}
