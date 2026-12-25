#pragma once
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"

// the heap itself lives in guest memory, laid out by guest_heap.c

namespace coreinit
{
	MEMHeapHandle MEMCreateFrmHeapEx(void* memStart, uint32 size, uint32 createFlags);
	void* MEMDestroyFrmHeap(MEMHeapHandle frmHeap);

	void* MEMAllocFromFrmHeapEx(MEMHeapHandle frmHeap, uint32 size, sint32 alignment);
	void MEMFreeToFrmHeap(MEMHeapHandle frmHeap, uint32 mode);

	void InitializeMEMFrmHeap();
}
