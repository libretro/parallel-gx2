#pragma once
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"

// the heap itself lives in guest memory, laid out by guest_heap.c

namespace coreinit
{
	MEMHeapHandle MEMInitBlockHeap(MEMHeapBase* memStart, void* startAddr, void* endAddr, void* initTrackMem, uint32 initTrackMemSize, uint32 createFlags);
	void* MEMDestroyBlockHeap(MEMHeapHandle hHeap);

	sint32 MEMAddBlockHeapTracking(MPTR heap, MPTR trackMem, uint32 trackMemSize);

	void InitializeMEMBlockHeap();
}
