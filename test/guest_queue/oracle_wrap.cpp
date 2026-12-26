// The old thread queues (oracle_queue.h from coreinit_Thread.h,
// oracle_queue.inc from coreinit_ThreadQueue.cpp) in namespace oracle over
// the core's precompiled header, a thread stood in for by its size and the
// field the queues read, and flat calls into them by guest
// address for queue_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		struct OSThread_t
		{
			uint8 _a[0x32C];
			sint32be effectivePriority;
			uint8 _b[0x680 - 0x330];
		};
		inline bool __OSHasSchedulerLock() { return true; }
		inline void cemu_assert_debug(bool) {}
// takeFirstFromQueue is the queue's own, called from the wakes
#define private public
#include "oracle_queue.h"
#undef private
#include "oracle_queue.inc"
	}
}

typedef oracle::coreinit::OSThread_t Thread;
typedef oracle::coreinit::OSThreadLink OSThreadLink;
typedef oracle::coreinit::OSThreadQueueInternal OSThreadQueueInternal;

template<typename T> static T* P(uint32_t a) { return a ? (T*)(memory_base + a) : nullptr; }

void oracle_set_base(uint8_t* base) { memory_base = base; }

void oracle_add(uint32_t q, uint32_t thread, uint32_t link)
{
	P<OSThreadQueueInternal>(q)->addThread(P<Thread>(thread), (OSThreadLink*)(memory_base + thread + link));
}

void oracle_add_by_priority(uint32_t q, uint32_t thread, uint32_t link)
{
	P<OSThreadQueueInternal>(q)->addThreadByPriority(P<Thread>(thread), (OSThreadLink*)(memory_base + thread + link));
}

void oracle_remove(uint32_t q, uint32_t thread, uint32_t link)
{
	P<OSThreadQueueInternal>(q)->removeThread(P<Thread>(thread), (OSThreadLink*)(memory_base + thread + link));
}

uint32_t oracle_take(uint32_t q, uint32_t link)
{
	Thread* t = P<OSThreadQueueInternal>(q)->takeFirstFromQueue(link);
	return t ? (uint32_t)((uint8*)t - memory_base) : 0;
}
