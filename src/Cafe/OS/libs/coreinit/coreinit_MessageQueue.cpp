#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_MessageQueue.h"
#include "Cafe/OS/libs/coreinit/msg_queue.h"

// the ring in msg_queue.c; its waits here, under the scheduler's lock

namespace coreinit
{
	void UpdateSystemMessageQueue();
	void HandleReceivedSystemMessage(OSMessage* msg);

	SysAllocator<OSMessageQueue> g_systemMessageQueue;
	SysAllocator<OSMessage, 16> _systemMessageQueueArray;

	static_assert(sizeof(OSMessageQueue) == MSGQ_SIZE && sizeof(OSMessage) == MSGQ_MESSAGE);

	static uint32 _guestAddr(const void* p)
	{
		return MEMPTR<void>((void*)p).GetMPTR();
	}

	void OSInitMessageQueueEx(OSMessageQueue* msgQueue, OSMessage* msgArray, uint32 msgCount, void* userData)
	{
		msgq_init((uint8*)msgQueue, _guestAddr(msgArray), msgCount, _guestAddr(userData));
		OSInitThreadQueueEx(&msgQueue->threadQueueReceive, msgQueue);
		OSInitThreadQueueEx(&msgQueue->threadQueueSend, msgQueue);
	}

	void OSInitMessageQueue(OSMessageQueue* msgQueue, OSMessage* msgArray, uint32 msgCount)
	{
		OSInitMessageQueueEx(msgQueue, msgArray, msgCount, nullptr);
	}

	bool OSReceiveMessage(OSMessageQueue* msgQueue, OSMessage* msg, uint32 flags)
	{
		bool isSystemMessageQueue = (msgQueue == g_systemMessageQueue);
		if(isSystemMessageQueue)
			UpdateSystemMessageQueue();
		__OSLockScheduler(msgQueue);
		while (msgq_empty((const uint8*)msgQueue))
		{
			if (!(flags & OS_MESSAGE_BLOCK))
			{
				__OSUnlockScheduler(msgQueue);
				return false;
			}
			msgQueue->threadQueueReceive.queueAndWait(OSGetCurrentThread());
		}
		const bool taken = msgq_take(memory_base, (uint8*)msgQueue, (uint8*)msg);
		// wake up any thread waiting to add a message
		if (taken && !msgQueue->threadQueueSend.isEmpty())
			msgQueue->threadQueueSend.wakeupSingleThreadWaitQueue(true);
		__OSUnlockScheduler(msgQueue);
		if (taken && isSystemMessageQueue)
			HandleReceivedSystemMessage(msg);
		return taken;
	}

	bool OSPeekMessage(OSMessageQueue* msgQueue, OSMessage* msg)
	{
		__OSLockScheduler(msgQueue);
		const bool r = msgq_peek(memory_base, (const uint8*)msgQueue, (uint8*)msg);
		__OSUnlockScheduler(msgQueue);
		return r;
	}

	sint32 OSSendMessage(OSMessageQueue* msgQueue, OSMessage* msg, uint32 flags)
	{
		__OSLockScheduler();
		while (msgq_full((const uint8*)msgQueue))
		{
			if (!(flags & OS_MESSAGE_BLOCK))
			{
				__OSUnlockScheduler();
				return 0;
			}
			msgQueue->threadQueueSend.queueAndWait(OSGetCurrentThread());
		}
		msgq_put(memory_base, (uint8*)msgQueue, (const uint8*)msg, (flags & OS_MESSAGE_HIGH_PRIORITY) != 0);
		// wake up any thread waiting to read a message
		if (!msgQueue->threadQueueReceive.isEmpty())
			msgQueue->threadQueueReceive.wakeupSingleThreadWaitQueue(true);
		__OSUnlockScheduler();
		return 1;
	}

	OSMessageQueue* OSGetSystemMessageQueue()
	{
		return g_systemMessageQueue.GetPtr();
	}

	void InitializeMessageQueue()
	{
		OSInitMessageQueue(g_systemMessageQueue.GetPtr(), _systemMessageQueueArray.GetPtr(), _systemMessageQueueArray.GetCount());

		cafeExportRegister("coreinit", OSInitMessageQueueEx, LogType::CoreinitThread);
		cafeExportRegister("coreinit", OSInitMessageQueue, LogType::CoreinitThread);
		cafeExportRegister("coreinit", OSReceiveMessage, LogType::CoreinitThread);
		cafeExportRegister("coreinit", OSPeekMessage, LogType::CoreinitThread);
		cafeExportRegister("coreinit", OSSendMessage, LogType::CoreinitThread);
		cafeExportRegister("coreinit", OSGetSystemMessageQueue, LogType::CoreinitThread);
	}
};

