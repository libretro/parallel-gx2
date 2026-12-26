// The old message queue (oracle_msgq.*, from coreinit_MessageQueue.*) in
// namespace oracle over the core's precompiled header, with its thread
// queues (never waited on: the test blocks only where nothing waits) and
// the scheduler's lock stood in for, and flat calls into it by guest
// address for msgq_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

namespace oracle
{
	namespace coreinit
	{
		struct OSThreadQueue
		{
			uint32be v[4];
			bool isEmpty() const { return true; }
			void queueAndWait(void*) {}
			void wakeupSingleThreadWaitQueue(bool) {}
		};
		inline void OSInitThreadQueueEx(OSThreadQueue*, void*) {}
		inline void __OSLockScheduler(void* = nullptr) {}
		inline void __OSUnlockScheduler(void* = nullptr) {}
		inline void* OSGetCurrentThread() { return nullptr; }
#include "oracle_msgq.h"
		OSMessageQueue* g_systemMessageQueue = nullptr;
		inline void UpdateSystemMessageQueue() {}
		inline void HandleReceivedSystemMessage(OSMessage*) {}
#include "oracle_msgq.inc"
	}
}

using oracle::coreinit::OSMessageQueue;
using oracle::coreinit::OSMessage;

static OSMessageQueue* Q(uint32_t q) { return (OSMessageQueue*)(memory_base + q); }

void oracle_msgq_init(uint32_t q, uint32_t array, uint32_t count, uint32_t user)
{
	oracle::coreinit::OSInitMessageQueueEx(Q(q), (OSMessage*)(memory_base + array), count, user ? memory_base + user : nullptr);
}

bool oracle_msgq_receive(uint32_t q, uint8_t* msg, uint32_t flags)
{
	return oracle::coreinit::OSReceiveMessage(Q(q), (OSMessage*)msg, flags);
}

bool oracle_msgq_peek(uint32_t q, uint8_t* msg)
{
	return oracle::coreinit::OSPeekMessage(Q(q), (OSMessage*)msg);
}

int32_t oracle_msgq_send(uint32_t q, const uint8_t* msg, uint32_t flags)
{
	return oracle::coreinit::OSSendMessage(Q(q), (OSMessage*)msg, flags);
}
