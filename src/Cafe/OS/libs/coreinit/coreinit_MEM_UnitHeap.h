#pragma once
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"

// the heap itself lives in guest memory, laid out by guest_heap.c

namespace coreinit
{
	MEMHeapBase* MEMCreateUnitHeapEx(void* memStart, uint32 heapSize, uint32 memBlockSize, uint32 alignment, uint32 createFlags);
	void* MEMDestroyUnitHeap(MEMHeapHandle hHeap);
}
