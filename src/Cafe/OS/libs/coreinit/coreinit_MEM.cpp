#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_FG.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM_ExpHeap.h"
#include "Cafe/OS/libs/coreinit/coreinit_Memory.h"
#include "Cafe/OS/RPL/rpl.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM_FrmHeap.h"
#include "coreinit_DynLoad.h"
#include "os_claims.h"
#include "guest_list.h"

// the system area is a block of memory that exists only in the emulator. It is used to simplify dynamic memory allocation for system data
// this partially overlaps with the system heap from coreinit_SysHeap.cpp -> Use SysHeap for everything
// bumped with a compare-and-swap, from any thread
static retro_atomic_int_t sysAreaAllocatorOffset;
// Where the allocator stood once the allocations that outlive a title had been
// made (the SysAllocators, which hand out their addresses for the life of the
// process). Everything above this line belongs to the title that is running.
static MPTR sysAreaPersistentOffset = 0;

// There is no free for this allocator, so without this a title's allocations -
// the 8MB system heap above all - stay taken after it stops, and the next title
// starts 8MB further up a 32MB area. The fourth launch in a process used to run
// it out and take the emulator down with "Ran out of system memory", which is
// what a reset, or a second game in one session, is.
void coreinit_markSysAreaPersistent()
{
	sysAreaPersistentOffset = (MPTR)retro_atomic_load_acquire_int(&sysAreaAllocatorOffset);
}

void coreinit_releaseSysAreaForTitle()
{
	retro_atomic_store_release_int(&sysAreaAllocatorOffset, (int)sysAreaPersistentOffset);
}

MPTR coreinit_allocFromSysArea(uint32 size, uint32 alignment)
{
	cemu_assert_debug(mmuRange_CEMU_AREA.isMapped());
	// deprecated, use OSAllocFromSystem instead (for everything but SysAllocator which probably should use its own allocator?)
	const uint32 offset = os_bump_alloc(&sysAreaAllocatorOffset, size, alignment, mmuRange_CEMU_AREA.getSize());
	if (offset == 0xFFFFFFFF)
	{
		cemuLog_log(LogType::Force, "Ran out of system memory");
		cemu_assert(false); // out of bounds
	}
	uint32 newMemOffset = mmuRange_CEMU_AREA.getBase() + offset;
	// The area is handed back when a title stops, so the second title to run in
	// a process gets memory the first one wrote in. A fresh mapping would have
	// been zero, and some of what is allocated here is read before it is
	// written, so give every caller the same thing the first one saw.
	memset(memory_getPointerFromVirtualOffset(newMemOffset), 0, size);
	return newMemOffset;
}

void coreinit_freeToSysArea(MPTR mem)
{
	// todo
}

namespace coreinit
{
	// the heaps made, by guest address, under the global heap lock
	mem_heap_table_t g_heapTable;
	static_assert(offsetof(MEMHeapBase, link) == MEM_HEAP_LINK && offsetof(MEMHeapBase, childList) == MEM_HEAP_CHILDREN);
	static_assert(sizeof(MEMList) == MEM_LIST_SIZE);

	bool g_slockInitialized = false;
	bool g_listsInitialized = false;

	MEMList g_list1;
	MEMList g_list2;
	MEMList g_list3;

	std::array<uint32, 3> gHeapFillValues{ 0xC3C3C3C3, 0xF3F3F3F3, 0xD3D3D3D3 };
	SysAllocator<OSSpinLock> gHeapGlobalLock;
	MEMHeapBase* gDefaultHeap;

	static uint32 _guestAddr(const void* p)
	{
		return MEMPTR<void>((void*)p).GetMPTR();
	}

	bool MEMHeapTable_Add(MEMHeapBase* heap)
	{
		OSUninterruptibleSpinLock_Acquire(&gHeapGlobalLock);
		const bool r = mem_heap_table_add(&g_heapTable, _guestAddr(heap));
		OSUninterruptibleSpinLock_Release(&gHeapGlobalLock);
		return r;
	}

	bool MEMHeapTable_Remove(MEMHeapBase* heap)
	{
		OSUninterruptibleSpinLock_Acquire(&gHeapGlobalLock);
		const bool r = mem_heap_table_remove(&g_heapTable, _guestAddr(heap));
		OSUninterruptibleSpinLock_Release(&gHeapGlobalLock);
		return r;
	}

	MEMHeapBase* _MEMList_FindContainingHeap(MEMList* list, MEMHeapBase* heap)
	{
		return (MEMHeapBase*)MEMPTR<void>(mem_heap_containing(memory_base, (const uint8*)list, _guestAddr(heap))).GetPtr();
	}

	bool MEMList_ContainsHeap(MEMList* list, MEMHeapBase* heap)
	{
		return mem_list_contains(memory_base, (const uint8*)list, _guestAddr(heap));
	}

	MEMList* MEMList_FindContainingHeap(MEMHeapBase* head)
	{
		MEMPTR<void> memBound;
		uint32be memBoundSize;
		OSGetMemBound(1, &memBound, &memBoundSize);

		MEMPTR<void> bucket;
		uint32be bucketSize;
		coreinit::OSGetForegroundBucket(&bucket, &bucketSize);

		if ((uintptr_t)memBound.GetPtr() > (uintptr_t)head || (uintptr_t)head >= (uintptr_t)memBound.GetPtr() + (uint32)memBoundSize)
		{
			if ((uintptr_t)bucket.GetPtr() > (uintptr_t)head || (uintptr_t)head >= (uintptr_t)bucket.GetPtr() + (uint32)bucketSize)
			{
				MEMHeapBase* containHeap = _MEMList_FindContainingHeap(&g_list1, head);
				if (containHeap)
					return &containHeap->childList;

				return &g_list1;
			}

			MEMHeapBase* containHeap = _MEMList_FindContainingHeap(&g_list3, head);
			if (containHeap)
				return &containHeap->childList;

			return &g_list3;
		}

		MEMHeapBase* containHeap = _MEMList_FindContainingHeap(&g_list2, head);
		if (containHeap)
			return &containHeap->childList;

		return &g_list2;
	}

	void MEMInitHeapBase(MEMHeapBase* heap, MEMHeapMagic magic, void* heapStart, void* heapEnd, uint32 createFlags)
	{
		memset(heap, 0, sizeof(MEMHeapBase));
		heap->magic = magic;
		heap->heapStart = heapStart;
		heap->heapEnd = heapEnd;
		heap->flags = (uint8)createFlags;

		MEMInitList(&heap->childList, 4);

		if (!g_slockInitialized)
		{
			OSInitSpinLock(&gHeapGlobalLock);
			g_slockInitialized = true;
		}

		if (!g_listsInitialized)
		{
			MEMInitList(&g_list1, offsetof(MEMHeapBase, link));
			MEMInitList(&g_list2, offsetof(MEMHeapBase, link));
			MEMInitList(&g_list3, offsetof(MEMHeapBase, link));
			g_listsInitialized = true;
		}

		OSInitSpinLock(&heap->spinlock);

		OSUninterruptibleSpinLock_Acquire(&gHeapGlobalLock);

		MEMList* list = MEMList_FindContainingHeap(heap);
		MEMAppendListObject(list, heap);

		OSUninterruptibleSpinLock_Release(&gHeapGlobalLock);
	}

	void MEMBaseDestroyHeap(MEMHeapBase* heap)
	{
		OSUninterruptibleSpinLock_Acquire(&gHeapGlobalLock);

		if (HAS_FLAG(heap->flags, MEM_HEAP_OPTION_THREADSAFE))
			OSUninterruptibleSpinLock_Acquire(&heap->spinlock);

		MEMList* containHeap = MEMList_FindContainingHeap(heap);
		cemu_assert_debug(MEMList_ContainsHeap(containHeap, heap));
		MEMRemoveListObject(containHeap, heap);

		if (HAS_FLAG(heap->flags, MEM_HEAP_OPTION_THREADSAFE))
			OSUninterruptibleSpinLock_Release(&heap->spinlock);

		OSUninterruptibleSpinLock_Release(&gHeapGlobalLock);
	}

	std::array<MEMHeapBase*, 9> sHeapBaseHandle{};

	MEMHeapBase* MEMGetBaseHeapHandle(uint32 index)
	{
		if (index >= sHeapBaseHandle.size())
			return nullptr;
		return sHeapBaseHandle[index];
	}

	MEMHeapBase* MEMSetBaseHeapHandle(uint32 index, MEMHeapBase* heapBase)
	{
		if (index >= sHeapBaseHandle.size())
			return nullptr;
		if (sHeapBaseHandle[index] != nullptr)
		{
			cemuLog_log(LogType::Force, "MEMSetBaseHeapHandle(): Trying to assign heap to non-empty slot");
			return sHeapBaseHandle[index];
		}
		sHeapBaseHandle[index] = heapBase;
		return nullptr;
	}

	uint32 MEMSetFillValForHeap(HEAP_FILL_TYPE type, uint32 value)
	{
		uint32 idx = (uint32)type;
		if (idx >= gHeapFillValues.size())
			return 0;
		OSUninterruptibleSpinLock_Acquire(&gHeapGlobalLock);
		const uint32 oldValue = gHeapFillValues[idx];
		gHeapFillValues[idx] = value;
		OSUninterruptibleSpinLock_Release(&gHeapGlobalLock);
		return oldValue;
	}

	uint32 MEMGetFillValForHeap(HEAP_FILL_TYPE type)
	{
		uint32 idx = (uint32)type;
		if (idx >= gHeapFillValues.size())
			return 0;
		OSUninterruptibleSpinLock_Acquire(&gHeapGlobalLock);
		const uint32 value = gHeapFillValues[idx];
		OSUninterruptibleSpinLock_Release(&gHeapGlobalLock);
		return value;
	}

	MEMHeapBase* MEMFindContainHeap(const void* memBlock)
	{
		MEMPTR<void> memBound;
		uint32be memBoundSize;
		OSGetMemBound(1, &memBound, &memBoundSize);

		MEMPTR<void> bucket;
		uint32be bucketSize;
		coreinit::OSGetForegroundBucket(&bucket, &bucketSize);

		OSUninterruptibleSpinLock_Acquire(&gHeapGlobalLock);

		MEMHeapBase* result;
		if ((uintptr_t)memBound.GetPtr() > (uintptr_t)memBlock || (uintptr_t)memBlock >= (uintptr_t)memBound.GetPtr() + (uint32)memBoundSize)
		{
			if ((uintptr_t)bucket.GetPtr() > (uintptr_t)memBlock || (uintptr_t)memBlock >= (uintptr_t)bucket.GetPtr() + (uint32)bucketSize)
			{
				result = _MEMList_FindContainingHeap(&g_list1, (MEMHeapBase*)memBlock);
			}
			else
			{
				if (coreinit::OSGetForegroundBucket(nullptr, nullptr) == 0)
				{
					cemu_assert_unimplemented(); // foreground required
					result = nullptr;
				}
				else
				{
					result = _MEMList_FindContainingHeap(&g_list3, (MEMHeapBase*)memBlock);
				}
			}
		}
		else
		{
			if (coreinit::OSGetForegroundBucket(nullptr, nullptr) == 0)
			{
				cemu_assert_unimplemented();  // foreground required
				result = nullptr;
			}
			else
			{
				result = _MEMList_FindContainingHeap(&g_list2, (MEMHeapBase*)memBlock);
			}
		}

		OSUninterruptibleSpinLock_Release(&gHeapGlobalLock);

		return result;
	}

	void* MEMCreateUserHeapHandle(void* heapAddress, uint32 heapSize)
	{
		MEMInitHeapBase((MEMHeapBase*)heapAddress, MEMHeapMagic::USER_HEAP, (uint8*)heapAddress + 0x40, (uint8*)heapAddress + heapSize, 0);
		return heapAddress;
	}

	/* MEM Heap list */

	// over guest_list.c; lists at host addresses, objects in guest memory

	void* MEMGetFirstListObject(MEMList* list)
	{
		return MEMGetNextListObject(list, nullptr);
	}

	void MEMInitList(MEMList* list, uint32 offset)
	{
		mem_list_init((uint8*)list, offset);
	}

	void MEMAppendListObject(MEMList* list, void* object)
	{
		mem_list_append(memory_base, (uint8*)list, _guestAddr(object));
	}

	void MEMPrependListObject(MEMList* list, void* object)
	{
		mem_list_prepend(memory_base, (uint8*)list, _guestAddr(object));
	}

	void MEMRemoveListObject(MEMList* list, void* object)
	{
		mem_list_remove(memory_base, (uint8*)list, _guestAddr(object));
	}

	void* MEMGetNextListObject(MEMList* list, void* object)
	{
		return MEMPTR<void>(mem_list_next(memory_base, (const uint8*)list, _guestAddr(object))).GetPtr();
	}

	void* MEMGetPrevListObject(MEMList* list, void* object)
	{
		return MEMPTR<void>(mem_list_prev(memory_base, (const uint8*)list, _guestAddr(object))).GetPtr();
	}

	void* MEMGetNthListObject(MEMList* list, uint32 index)
	{
		return MEMPTR<void>(mem_list_nth(memory_base, (const uint8*)list, index)).GetPtr();
	}

	/* Default allocators */

	MEMHeapBase* MEMDefaultHeap_Init(void* mem, uint32 size)
	{
		MEMHeapBase* heap = MEMCreateExpHeapEx(mem, size, 4);
		gDefaultHeap = heap;
		cemu_assert_debug(heap);
		return heap;
	}

	void* default_MEMAllocFromDefaultHeap(uint32 size)
	{
		void* mem = MEMAllocFromExpHeapEx(gDefaultHeap, size, 0x40);
		cemuLog_logDebug(LogType::CoreinitMem, "MEMAllocFromDefaultHeap(0x{:08x}) Result: 0x{:08x}", size, memory_getVirtualOffsetFromPointer(mem));
		return mem;
	}

	void export_default_MEMAllocFromDefaultHeap(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamU32(size, 0);
		MEMPTR<void> mem = default_MEMAllocFromDefaultHeap(size);
		osLib_returnFromFunction(hCPU, mem.GetMPTR());
	}

	void* default_MEMAllocFromDefaultHeapEx(uint32 size, sint32 alignment)
	{
		void* mem = MEMAllocFromExpHeapEx(gDefaultHeap, size, alignment);
		cemuLog_logDebug(LogType::CoreinitMem, "MEMAllocFromDefaultHeap(0x{:08x},{}) Result: 0x{:08x}", size, alignment, memory_getVirtualOffsetFromPointer(mem));
		return mem;
	}

	void export_default_MEMAllocFromDefaultHeapEx(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamU32(size, 0);
		ppcDefineParamS32(alignment, 1);
		MEMPTR<void> mem = default_MEMAllocFromDefaultHeapEx(size, alignment);
		osLib_returnFromFunction(hCPU, mem.GetMPTR());
	}

	void default_MEMFreeToDefaultHeap(void* mem)
	{
		MEMFreeToExpHeap(gDefaultHeap, mem);
	}

	void export_default_MEMFreeToDefaultHeap(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamMEMPTR(mem, void, 0);
		default_MEMFreeToDefaultHeap(mem.GetPtr());
		osLib_returnFromFunction(hCPU, 0);
	}

	void default_DynLoadAlloc(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamS32(size, 0);
		ppcDefineParamS32(alignment, 1);
		ppcDefineParamMEMPTR(memResultPtr, uint32be, 2);
		MPTR mem = PPCCoreCallback(gCoreinitData->MEMAllocFromDefaultHeapEx.GetMPTR(), size, alignment);
		*memResultPtr = mem;
		osLib_returnFromFunction(hCPU, 0);
	}

	void default_DynLoadFree(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamMEMPTR(mem, void, 0);
		PPCCoreCallback(gCoreinitData->MEMFreeToDefaultHeap.GetMPTR(), mem);
		osLib_returnFromFunction(hCPU, 0);
	}

	void* _weak_MEMAllocFromDefaultHeapEx(uint32 size, sint32 alignment)
	{
		MEMPTR<void> r{ PPCCoreCallback(gCoreinitData->MEMAllocFromDefaultHeapEx.GetMPTR(), size, alignment) };
		return r.GetPtr();
	}

	void* _weak_MEMAllocFromDefaultHeap(uint32 size)
	{
		MEMPTR<void> r{ PPCCoreCallback(gCoreinitData->MEMAllocFromDefaultHeap.GetMPTR(), size) };
		return r.GetPtr();
	}

	void _weak_MEMFreeToDefaultHeap(void* ptr)
	{
		PPCCoreCallback(gCoreinitData->MEMFreeToDefaultHeap.GetMPTR(), ptr);
	}

	void coreinitExport_MEMAllocFromAllocator(PPCInterpreter_t* hCPU)
	{
		MEMAllocator* memAllocator = (MEMAllocator*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
		// redirect execution to allocator alloc callback
		hCPU->instructionPointer = memAllocator->func->funcAlloc.GetMPTR();
	}

	void coreinitExport_MEMFreeToAllocator(PPCInterpreter_t* hCPU)
	{
		MEMAllocator* memAllocator = (MEMAllocator*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
		// redirect execution to allocator free callback
		hCPU->instructionPointer = memAllocator->func->funcFree.GetMPTR();
	}

	void _DefaultHeapAllocator_Alloc(PPCInterpreter_t* hCPU)
	{
		hCPU->gpr[3] = hCPU->gpr[4];
		hCPU->instructionPointer = gCoreinitData->MEMAllocFromDefaultHeap.GetMPTR();
	}

	void _DefaultHeapAllocator_Free(PPCInterpreter_t* hCPU)
	{
		hCPU->gpr[3] = hCPU->gpr[4];
		hCPU->instructionPointer = gCoreinitData->MEMFreeToDefaultHeap.GetMPTR();
	}

	SysAllocator<MEMAllocatorFunc> gDefaultHeapAllocator;

	void coreinitExport_MEMInitAllocatorForDefaultHeap(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamStructPtr(memAllocator, MEMAllocator, 0);

		gDefaultHeapAllocator->funcAlloc = PPCInterpreter_makeCallableExportDepr(_DefaultHeapAllocator_Alloc);
		gDefaultHeapAllocator->funcFree = PPCInterpreter_makeCallableExportDepr(_DefaultHeapAllocator_Free);

		memAllocator->func = gDefaultHeapAllocator.GetPtr();
		memAllocator->heap = MEMPTR<void>(MEMGetBaseHeapHandle(1));
		memAllocator->param1 = 0;
		memAllocator->param2 = 0;

		osLib_returnFromFunction(hCPU, 0);
	}

	void InitDefaultHeaps(MEMPTR<MEMHeapBase>& mem1Heap, MEMPTR<MEMHeapBase>& memFGHeap, MEMPTR<MEMHeapBase>& mem2Heap)
	{
		mem1Heap = nullptr;
		memFGHeap = nullptr;
		mem2Heap = nullptr;

		gCoreinitData->MEMAllocFromDefaultHeap = RPLLoader_MakePPCCallable(export_default_MEMAllocFromDefaultHeap);
		gCoreinitData->MEMAllocFromDefaultHeapEx = RPLLoader_MakePPCCallable(export_default_MEMAllocFromDefaultHeapEx);
		gCoreinitData->MEMFreeToDefaultHeap = RPLLoader_MakePPCCallable(export_default_MEMFreeToDefaultHeap);

		if (OSGetForegroundBucket(nullptr, nullptr))
		{
			MEMPTR<void> memBound;
			uint32be memBoundSize;
			OSGetMemBound(1, &memBound, &memBoundSize);
			mem1Heap = MEMCreateFrmHeapEx(memBound.GetPtr(), (uint32)memBoundSize, 0);

			OSGetForegroundBucketFreeArea(&memBound, &memBoundSize);
			memFGHeap = MEMCreateFrmHeapEx(memBound.GetPtr(), (uint32)memBoundSize, 0);
		}

		MEMPTR<void> memBound;
		uint32be memBoundSize;
		OSGetMemBound(2, &memBound, &memBoundSize);
		mem2Heap = MEMDefaultHeap_Init(memBound.GetPtr(), (uint32)memBoundSize);

		// set DynLoad allocators
		OSDynLoad_SetAllocator(RPLLoader_MakePPCCallable(default_DynLoadAlloc), RPLLoader_MakePPCCallable(default_DynLoadFree));
		OSDynLoad_SetTLSAllocator(RPLLoader_MakePPCCallable(default_DynLoadAlloc), RPLLoader_MakePPCCallable(default_DynLoadFree));
	}

	void CoreInitDefaultHeap(/* ukn */)
	{
		cemu_assert_unimplemented();
	}

    void MEMResetToDefaultState()
    {
        for (auto& it : sHeapBaseHandle)
            it = nullptr;

        memset(&g_heapTable, 0, sizeof(g_heapTable));
        g_slockInitialized = false;
        g_listsInitialized = false;
        gDefaultHeap = nullptr;

        memset(&g_list1, 0, sizeof(g_list1));
        memset(&g_list2, 0, sizeof(g_list2));
        memset(&g_list3, 0, sizeof(g_list3));
    }

	void InitializeMEM()
	{
        MEMResetToDefaultState();

		cafeExportRegister("coreinit", CoreInitDefaultHeap, LogType::CoreinitMem);

		osLib_addFunction("coreinit", "MEMInitAllocatorForDefaultHeap", coreinitExport_MEMInitAllocatorForDefaultHeap);
		osLib_addFunction("coreinit", "MEMAllocFromAllocator", coreinitExport_MEMAllocFromAllocator);
		osLib_addFunction("coreinit", "MEMFreeToAllocator", coreinitExport_MEMFreeToAllocator);

		cafeExportRegister("coreinit", MEMGetBaseHeapHandle, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMSetBaseHeapHandle, LogType::CoreinitMem);

		cafeExportRegister("coreinit", MEMFindContainHeap, LogType::CoreinitMem);

		cafeExportRegister("coreinit", MEMGetFillValForHeap, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMSetFillValForHeap, LogType::CoreinitMem);

		cafeExportRegister("coreinit", MEMCreateUserHeapHandle, LogType::CoreinitMem);

		cafeExportRegister("coreinit", MEMInitList, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMPrependListObject, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMAppendListObject, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMRemoveListObject, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetNextListObject, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetNthListObject, LogType::CoreinitMem);
		cafeExportRegister("coreinit", MEMGetPrevListObject, LogType::CoreinitMem);
	}

}
