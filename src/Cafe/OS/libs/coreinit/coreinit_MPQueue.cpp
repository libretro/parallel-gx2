#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_MPQueue.h"
#include "Cafe/OS/libs/coreinit/coreinit_Time.h"
#include "Cafe/HW/Espresso/PPCCallback.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "Cafe/OS/libs/coreinit/mp_queue.h"

// titles that utilize MP task queue: Yoshi's Woolly World, Fast Racing Neo, Tokyo Mirage Sessions, Mii Maker

// The states and counts are mp_queue.c's; running the tasks' functions,
// their times and the waits are here.

#define AcquireMPQLock() OSFastMutex_Lock(s_workaroundMutex.GetPtr())
#define ReleaseMPQLock() OSFastMutex_Unlock(s_workaroundMutex.GetPtr())

namespace coreinit
{
	static_assert(sizeof(MPTask) == MP_TASK_SIZE && sizeof(MPTaskQ) == MP_TASKQ_SIZE && offsetof(MPTaskQ, spinlock) == MP_TASKQ_SPINLOCK);
	static_assert(sizeof(MPTaskQInfo) == MP_TASKQ_INFO_SIZE && sizeof(MPTaskInfo) == MP_TASK_INFO_SIZE && offsetof(MPTaskInfo, runtime) == 0x10);

	// One lock for every task queue, a workaround for a race condition: a
	// guest fast mutex (a compare-and-swap when free), held by the guest
	// thread, where a host spinlock was
	SysAllocator<OSFastMutex> s_workaroundMutex;
	/*
		Race condition pseudo-code:

		WorkerThreads:
			take a task (MPDequeTask) and run it (MPRunTask), until none is left

		MainThread:
			queue the tasks, wait for them to be done (MPWaitTaskQWithTimeout),
			then stop the queue (MPTermTaskQ) and make it again (MPInitTaskQ)

		The race condition then happens when a worker thread calls MPDequeTask or MPRunTask while MPInitTaskQ is being executed on the main thread.
		Since MPInitTaskQ (re)initializes the internal spinlock it's not thread-safe, leading to a corruption of the spinlock state for other threads

		We work around this by using a global spinlock instead of the taskQ specific one
	*/

	static uint32 _guestAddr(const void* p)
	{
		return MEMPTR<void>((void*)p).GetMPTR();
	}

	// the task's function on this core, timed
	static void _MPRunTaskFunction(MPTask* task)
	{
		const auto startTime = OSGetSystemTime();
		mpq_task_start(memory_base, _guestAddr(task), OSGetCoreId());
		const uint32 result = PPCCoreCallback(task->taskFunc.func, task->taskFunc.data, task->taskFunc.size);
		mpq_task_finish(memory_base, _guestAddr(task), result, (sint64)(OSGetSystemTime() - startTime));
	}

	void MPInitTask(MPTask* task, void* func, void* data, uint32 size)
	{
		AcquireMPQLock();
		mpq_task_init(memory_base, _guestAddr(task), _guestAddr(func), _guestAddr(data), size);
		ReleaseMPQLock();
	}

	bool MPTermTask(MPTask* task)
	{
		return true;
	}

	bool MPRunTask(MPTask* task)
	{
		AcquireMPQLock();
		const bool run = mpq_run_begin(memory_base, _guestAddr(task));
		ReleaseMPQLock();
		if (!run)
			return false;
		_MPRunTaskFunction(task);
		const uint32 taskQ = mpq_task_queue(memory_base, _guestAddr(task));
		cemu_assert_debug(mpq_state(memory_base, taskQ) != MP_TASKQ_DONE);
		AcquireMPQLock();
		mpq_run_end(memory_base, taskQ, 1);
		ReleaseMPQLock();
		return true;
	}

	bool MPGetTaskInfo(MPTask* task, MPTaskInfo* info)
	{
		mpq_task_info(memory_base, _guestAddr(task), (uint8*)info);
		return true;
	}

	void* MPGetTaskUserData(MPTask* task)
	{
		return task->userdata.GetPtr();
	}

	void MPSetTaskUserData(MPTask* task, void* userdata)
	{
		task->userdata = userdata;
	}

	void MPInitTaskQ(MPTaskQ* taskQ, MPTask** tasks, uint32 taskCount)
	{
		AcquireMPQLock();
		OSInitSpinLock(&taskQ->spinlock);
		mpq_init(memory_base, _guestAddr(taskQ), _guestAddr(tasks), taskCount);
		ReleaseMPQLock();
	}

	bool MPEnqueTask(MPTaskQ* taskq, MPTask* task)
	{
		AcquireMPQLock();
		const bool r = mpq_enqueue(memory_base, _guestAddr(taskq), _guestAddr(task));
		ReleaseMPQLock();
		return r;
	}

	bool MPTermTaskQ(MPTaskQ* taskq)
	{
		// workaround code for TMS
		AcquireMPQLock();
		mpq_term(memory_base, _guestAddr(taskq));
		while (mpq_running(memory_base, _guestAddr(taskq)) != 0)
		{
			// wait for tasks to finish
			ReleaseMPQLock();
			OSYieldThread();
			AcquireMPQLock();
		}
		ReleaseMPQLock();
		return true;
	}

	bool MPGetTaskQInfo(MPTaskQ* taskq, MPTaskQInfo* info)
	{
		AcquireMPQLock();
		mpq_info(memory_base, _guestAddr(taskq), (uint8*)info);
		ReleaseMPQLock();
		return true;
	}

	bool MPStartTaskQ(MPTaskQ* taskq)
	{
		AcquireMPQLock();
		const bool r = mpq_start(memory_base, _guestAddr(taskq));
		ReleaseMPQLock();
		return r;
	}

	bool MPRunTasksFromTaskQ(MPTaskQ* taskq, int granularity)
	{
		const uint32 q = _guestAddr(taskq);
		uint32 result = 0;
		while (true)
		{
			const uint32 state = mpq_state(memory_base, q);
			if (state != MP_TASKQ_RUN)
				return (state & MP_TASKQ_DONE) != 0;

			uint32 first = 0, count = 0;
			AcquireMPQLock();
			const bool taken = mpq_take(memory_base, q, granularity, &first, &count);
			ReleaseMPQLock();
			if (!taken)
				break;

			// since we are having a granularity parameter, we might want to give the scheduler the chance for other stuff when having multiple tasks
			if (result != 0)
				PPCCore_switchToScheduler();

			for (uint32 i = first; i < first + count; ++i)
			{
				MPTask* task = (MPTask*)MEMPTR<void>(mpq_task_at(memory_base, q, i)).GetPtr();
				result = task->thisptr.GetMPTR();
				_MPRunTaskFunction(task);
			}

			AcquireMPQLock();
			mpq_run_end(memory_base, q, count);
			ReleaseMPQLock();
		}
		return result != 0;
	}

	bool MPStopTaskQ(MPTaskQ* taskq)
	{
		AcquireMPQLock();
		const bool r = mpq_stop(memory_base, _guestAddr(taskq));
		ReleaseMPQLock();
		return r;
	}

	bool MPWaitTaskQ(MPTaskQ* taskQ, uint32 waitState)
	{
		size_t loopCounter = 0;
		while (!mpq_wait_met(mpq_state(memory_base, _guestAddr(taskQ)), waitState))
		{
			if (loopCounter > 0)
				coreinit::OSSleepTicks(EspressoTime::ConvertNsToTimerTicks(50000)); // sleep thread for 0.05ms to give other threads a chance to run (avoids softlocks in YWW)
			else
				PPCCore_switchToScheduler();
			loopCounter++;
		}
		return true;
	}

	bool MPWaitTaskQWithTimeout(MPTaskQ* taskQ, uint32 waitState, sint64 timeout)
	{
		const auto startTime = OSGetSystemTime();
		const auto timerTicks = EspressoTime::ConvertNsToTimerTicks(timeout);
		const auto endTime = startTime + timerTicks;

		while (!mpq_wait_met(mpq_state(memory_base, _guestAddr(taskQ)), waitState))
		{
			if (OSGetSystemTime() >= endTime)
			{
				if (waitState == MP_TASKQ_STATE_DONE)
					cemuLog_log(LogType::Force, "MPWaitTaskQWithTimeout(): Timeout occurred while waiting for done-only state");
				return false;
			}
			PPCCore_switchToScheduler();
		}
		return true;
	}

	MPTask* MPDequeTask(MPTaskQ* taskq)
	{
		if (mpq_state(memory_base, _guestAddr(taskq)) != MP_TASKQ_RUN)
			return nullptr;
		AcquireMPQLock();
		const uint32 task = mpq_deque(memory_base, _guestAddr(taskq));
		ReleaseMPQLock();
		return (MPTask*)MEMPTR<void>(task).GetPtr();
	}

	uint32 MPDequeTasks(MPTaskQ* taskq, MPTask** tasks, sint32 maxTasks)
	{
		if (mpq_state(memory_base, _guestAddr(taskq)) != MP_TASKQ_RUN)
			return 0;
		AcquireMPQLock();
		const uint32 n = mpq_deque_tasks(memory_base, _guestAddr(taskq), (uint8*)tasks, maxTasks);
		ReleaseMPQLock();
		return n;
	}

	bool MPResetTaskQ(MPTaskQ* taskq)
	{
		AcquireMPQLock();
		const bool r = mpq_reset(memory_base, _guestAddr(taskq));
		ReleaseMPQLock();
		return r;
	}

	void InitializeMP()
	{
		OSFastMutex_Init(s_workaroundMutex.GetPtr(), nullptr);
		// task
		cafeExportRegister("coreinit", MPInitTask, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPTermTask, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPRunTask, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPGetTaskInfo, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPGetTaskUserData, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPSetTaskUserData, LogType::CoreinitMP);

		// taskq
		cafeExportRegister("coreinit", MPInitTaskQ, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPResetTaskQ, LogType::CoreinitMP);

		cafeExportRegister("coreinit", MPEnqueTask, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPDequeTask, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPDequeTasks, LogType::CoreinitMP);

		cafeExportRegister("coreinit", MPRunTasksFromTaskQ, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPStartTaskQ, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPWaitTaskQ, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPWaitTaskQWithTimeout, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPStopTaskQ, LogType::CoreinitMP);

		cafeExportRegister("coreinit", MPTermTaskQ, LogType::CoreinitMP);
		cafeExportRegister("coreinit", MPGetTaskQInfo, LogType::CoreinitMP);
	}
}
