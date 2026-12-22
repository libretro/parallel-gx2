#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "iosu_ioctl.h"
#include "ioctl_queue.h"

// deprecated IOCTL handling code, over the C queues (ioctl_queue.c)

// ready before any title can push
[[maybe_unused]] static const bool sIoctlQueuesReady = ioctl_queue_init();

sint32 iosuIoctl_pushAndWait(uint32 ioctlHandle, ioQueueEntry_t* ioQueueEntry)
{
	if (ioctlHandle != IOS_DEVICE_ACT && ioctlHandle != IOS_DEVICE_ACP_MAIN && ioctlHandle != IOS_DEVICE_MCP && ioctlHandle != IOS_DEVICE_BOSS && ioctlHandle != IOS_DEVICE_NIM && ioctlHandle != IOS_DEVICE_FPD)
	{
		cemuLog_logDebug(LogType::Force, "Unsupported IOSU device {}", ioctlHandle);
		cemu_assert_debug(false);
		return 0;
	}
	__OSLockScheduler();
	ioQueueEntry->ppcThread = coreinit::OSGetCurrentThread();
	if (!ioctl_queue_push(ioctlHandle, ioQueueEntry))
	{
		__OSUnlockScheduler();
		cemuLog_log(LogType::Force, "IOSU device {} queue full: request refused", ioctlHandle);
		return -1;
	}
	coreinit::__OSSuspendThreadInternal(coreinit::OSGetCurrentThread());
	if (ioQueueEntry->isCompleted == false)
		assert_dbg();
	__OSUnlockScheduler();
	return ioQueueEntry->returnValue;
}

// The deprecated IOSU threads park in their queue's wait and have no way out
// of their own: they are detached and their loops never end. A libretro core
// gets unloaded, so a shutdown lets each of them out to leave.
void iosuIoctl_requestShutdown()
{
	ioctl_queue_shutdown();
}

// Each worker counts itself in while it is alive and out on its way past its
// loop, so whether they have stopped has an answer.
IosuIoctlWorkerScope::IosuIoctlWorkerScope()
{
	ioctl_queue_worker_enter();
}

IosuIoctlWorkerScope::~IosuIoctlWorkerScope()
{
	ioctl_queue_worker_leave();
}

uint32 iosuIoctl_runningWorkerCount()
{
	return ioctl_queue_workers();
}

// The one wait in this core that still has a deadline, and it is the one whose
// threads cannot be joined: upstream detaches these and keeps no handle, which
// is a decision to leak them rather than to let them hold a shutdown up. So
// this cannot be a join, and an unbounded version of it would hand the frontend
// a hang in exchange for a worker that was never going to come back anyway.
// Asleep until the last of them leaves; the deadline only bounds it.
bool iosuIoctl_waitForWorkersToStop(int timeoutMs)
{
	return ioctl_queue_wait_workers(timeoutMs);
}

// Anything still queued belongs to a title that has ended, and the emulated
// thread that put it there went with it. Only once the workers are gone.
void iosuIoctl_resetAfterWorkersStopped()
{
	cemu_assert_debug(ioctl_queue_workers() == 0);
	ioctl_queue_clear();
}

// The shutdown above is a latch, and a libretro core is asked to come back:
// the frontend deinitialises this core when content is closed and initialises
// it again for the next content, in the same process, without unloading the
// library. With the latch left set, the next title's requests would go into
// queues nobody reads.
void iosuIoctl_clearShutdown()
{
	ioctl_queue_clear_shutdown();
}

ioQueueEntry_t* iosuIoctl_getNextWithWait(uint32 deviceIndex)
{
	return (ioQueueEntry_t*)ioctl_queue_wait(deviceIndex);
}

void iosuIoctl_completeRequest(ioQueueEntry_t* ioQueueEntry, uint32 returnValue)
{
	ioQueueEntry->returnValue = returnValue;
	ioQueueEntry->isCompleted = true;
	coreinit::OSResumeThread(ioQueueEntry->ppcThread);
}

void iosuIoctl_init()
{
	ioctl_queue_clear();
}
