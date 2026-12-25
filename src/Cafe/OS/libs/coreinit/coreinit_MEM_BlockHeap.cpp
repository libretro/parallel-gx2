#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM_BlockHeap.h"
#include "Cafe/OS/libs/coreinit/guest_heap.h"

// The block heap's exports over guest_heap.c: its tracks under the
// scheduler's lock, its allocatable size under the heap's

namespace coreinit
{
	static uint32 _guestAddr(const void* p)
	{
		return MEMPTR<void>((void*)p).GetMPTR();
	}

	static bool _isBlockHeap(MPTR heap)
	{
		return heap != MPTR_NULL && MEMPTR<MEMHeapBase>(heap)->magic == MEMHeapMagic::BLOCK_HEAP;
	}

	MEMHeapHandle MEMInitBlockHeap(MEMHeapBase* memStart, void* startAddr, void* endAddr, void* initTrackMem, uint32 initTrackMemSize, uint32 createFlags)
	{
		if (memStart == nullptr || startAddr == nullptr || endAddr == nullptr || (uintptr_t)startAddr >= (uintptr_t)endAddr)
			return nullptr;

		if (initTrackMemSize == 0)
			initTrackMem = nullptr;
		else if (initTrackMem == nullptr)
			initTrackMemSize = 0;

		MEMInitHeapBase(memStart, MEMHeapMagic::BLOCK_HEAP, startAddr, endAddr, createFlags);
		blkh_init(memory_base, _guestAddr(memStart), _guestAddr(startAddr), _guestAddr(endAddr));

		if (HAS_FLAG(memStart->flags, MEM_HEAP_OPTION_FILL))
			cemu_assert_unimplemented();

		if (initTrackMemSize != 0)
		{
			if (MEMAddBlockHeapTracking(_guestAddr(memStart), _guestAddr(initTrackMem), initTrackMemSize) != 0)
			{
				MEMBaseDestroyHeap(memStart);
				return nullptr;
			}
		}

		MEMHeapTable_Add(memStart);
		return memStart;
	}

	void* MEMDestroyBlockHeap(MEMHeapHandle hHeap)
	{
		if (!hHeap)
			return nullptr;
		cemu_assert_debug(hHeap->magic == MEMHeapMagic::BLOCK_HEAP);
		MEMBaseDestroyHeap(hHeap);
		MEMHeapTable_Remove(hHeap);
		memset(hHeap, 0x00, BLKH_HEADER_SIZE);
		return hHeap;
	}

	sint32 MEMGetAllocatableSizeForBlockHeapEx(MEMHeapHandle blockHeap, sint32 alignment)
	{
		if (!blockHeap || blockHeap->magic != MEMHeapMagic::BLOCK_HEAP)
		{
			cemuLog_log(LogType::Force, "MEMGetAllocatableSizeForBlockHeapEx(): Not a valid block heap");
			return 0;
		}
		blockHeap->AcquireLock();
		const uint32 size = blkh_allocatable(memory_base, _guestAddr(blockHeap), alignment);
		blockHeap->ReleaseLock();
		return (sint32)size;
	}

	sint32 MEMAddBlockHeapTracking(MPTR heap, MPTR trackMem, uint32 trackMemSize)
	{
		if (!_isBlockHeap(heap))
			return 0;
		// todo: the heap's lock (if made thread-safe) rather than the scheduler's
		__OSLockScheduler();
		const sint32 r = blkh_add_tracking(memory_base, heap, trackMem, trackMemSize);
		__OSUnlockScheduler();
		return r;
	}

	uint32 MEMGetTrackingLeftInBlockHeap(MPTR heap)
	{
		if (!_isBlockHeap(heap))
			return 0;
		return blkh_tracking_left(memory_base, heap);
	}

	MPTR MEMAllocFromBlockHeapEx(MPTR heap, uint32 size, sint32 alignment)
	{
		if (!_isBlockHeap(heap))
			return MPTR_NULL;
		cemu_assert_debug(alignment == 0 || std::popcount<unsigned int>(alignment < 0 ? 0u - (uint32)alignment : (uint32)alignment) == 1);
		__OSLockScheduler();
		const MPTR mem = blkh_alloc(memory_base, heap, size, alignment);
		__OSUnlockScheduler();
		return mem;
	}

	void MEMFreeToBlockHeap(MPTR heap, MPTR memAddr)
	{
		if (!_isBlockHeap(heap))
			return;
		__OSLockScheduler();
		blkh_free(memory_base, heap, memAddr);
		__OSUnlockScheduler();
	}

	uint32 MEMGetTotalFreeSizeForBlockHeap(MEMHeapHandle blockHeap)
	{
		if (!blockHeap || blockHeap->magic != MEMHeapMagic::BLOCK_HEAP)
			return 0;
		__OSLockScheduler();
		const uint32 size = blkh_total_free(memory_base, _guestAddr(blockHeap));
		__OSUnlockScheduler();
		return size;
	}

	void InitializeMEMBlockHeap()
	{
		cafeExportRegister("coreinit", MEMInitBlockHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMDestroyBlockHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetAllocatableSizeForBlockHeapEx, LogType::CoreinitMem);

		cafeExportRegister("coreinit", MEMAddBlockHeapTracking, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetTrackingLeftInBlockHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMAllocFromBlockHeapEx, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMFreeToBlockHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetTotalFreeSizeForBlockHeap, LogType::CoreinitMem);
	}
}
