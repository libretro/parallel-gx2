#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "Cafe/OS/libs/coreinit/coreinit_Spinlock.h"
#include "Cafe/OS/libs/coreinit/coreinit_Time.h"
#include "Cafe/OS/libs/coreinit/coreinit.h"
#include "Cafe/OS/libs/coreinit/guest_spinlock.h"

namespace coreinit
{
	void __OSBoostThread(OSThread_t* thread)
	{
		__OSLockScheduler();
		thread->stateFlags |= 0x20000;
		thread->context.boostCount += 1;
		__OSUpdateThreadEffectivePriority(thread); // sets thread->effectivePriority to zero since boostCount != 0
		__OSUnlockScheduler();
	}

	void __OSDeboostThread(OSThread_t* thread)
	{
		__OSLockScheduler();
		cemu_assert_debug(thread->context.boostCount != 0);
		thread->context.boostCount -= 1;
		if (thread->context.boostCount == 0)
		{
			thread->stateFlags &= ~0x20000;
			__OSUpdateThreadEffectivePriority(thread);
			// todo - reschedule if lower priority than other threads on current core?
		}
		__OSUnlockScheduler();
	}

	// the owner and the count are guest_spinlock.c's; the waits, the boost and
	// the interrupt mask are here
	static_assert(sizeof(OSSpinLock) == GSPIN_SIZE);

	static uint32 _me(OSThread_t* thread)
	{
		return MEMPTR<OSThread_t>(thread).GetMPTR();
	}

	static uint8* _lock(OSSpinLock* spinlock)
	{
		return (uint8*)spinlock;
	}

	void OSInitSpinLock(OSSpinLock* spinlock)
	{
		gspin_init(_lock(spinlock), MEMPTR<OSSpinLock>(spinlock).GetMPTR());
	}

	// taken by the current thread, yielding while another has it, until the
	// timeout (0: none) passes; false then
	static bool _OSSpinLockTake(OSSpinLock* spinlock, OSThread_t* currentThread, bool withTimeout, uint64 timeout, bool pause)
	{
		const uint32 me = _me(currentThread);
		int r = gspin_try(_lock(spinlock), me);
		if (r == GSPIN_AGAIN)
			return true;
		const uint64 timeoutValue = withTimeout ? OSGetSystemTime() + coreinit::EspressoTime::ConvertNsToTimerTicks(timeout) : 0;
		while (r == GSPIN_BUSY)
		{
			if (pause)
				_mm_pause();
			else
				OSYieldThread();
			if (withTimeout && OSGetSystemTime() >= timeoutValue)
				return false;
			r = gspin_try(_lock(spinlock), me);
		}
		if (r == GSPIN_TAKEN)
			__OSBoostThread(currentThread);
		return true;
	}

	bool OSAcquireSpinLock(OSSpinLock* spinlock)
	{
		return _OSSpinLockTake(spinlock, OSGetCurrentThread(), false, 0, false);
	}

	bool OSTryAcquireSpinLock(OSSpinLock* spinlock)
	{
		OSThread_t* currentThread = OSGetCurrentThread();
		const int r = gspin_try(_lock(spinlock), _me(currentThread));
		if (r == GSPIN_BUSY)
			return false;
		if (r == GSPIN_TAKEN)
			__OSBoostThread(currentThread);
		return true;
	}

	bool OSTryAcquireSpinLockWithTimeout(OSSpinLock* spinlock, uint64 timeout)
	{
		// used by CoD: Ghosts
		cemu_assert_debug((timeout >> 63) == 0); // negative?
		return _OSSpinLockTake(spinlock, OSGetCurrentThread(), true, timeout, false);
	}

	bool OSReleaseSpinLock(OSSpinLock* spinlock)
	{
		OSThread_t* currentThread = OSGetCurrentThread();
		const int r = gspin_release(_lock(spinlock), _me(currentThread));
		if (r == GSPIN_NOT_OWNER)
		{
			// the old code spun here for good
			cemuLog_logOnce(LogType::APIErrors, "OSReleaseSpinLock(): Lock is not held by the calling thread");
			return false;
		}
		if (r == GSPIN_LAST)
		{
			gspin_give(_lock(spinlock), _me(currentThread));
			__OSDeboostThread(currentThread);
		}
		return true;
	}

	bool OSUninterruptibleSpinLock_Acquire(OSSpinLock* spinlock)
	{
		// frequently used by VC DS
		OSThread_t* currentThread = OSGetCurrentThread();
		cemu_assert_debug(currentThread != nullptr);
		const uint32 me = _me(currentThread);
		int r = gspin_try(_lock(spinlock), me);
		if (r == GSPIN_AGAIN)
			return true;
		if (r == GSPIN_BUSY)
		{
			// loop until lock acquired
			if (coreinit::__CemuIsMulticoreMode())
			{
				while ((r = gspin_try(_lock(spinlock), me)) == GSPIN_BUSY)
					_mm_pause();
			}
			else
			{
				// we are in single-core mode and the lock will never be released unless we let other threads resume work
				// to avoid an infinite loop we have no choice but to yield the thread even it is in an uninterruptible state
				if( !OSIsInterruptEnabled() )
					cemuLog_logOnce(LogType::APIErrors, "OSUninterruptibleSpinLock_Acquire(): Lock is occupied which requires a wait but current thread is already in an uninterruptible state (Avoid cascaded OSDisableInterrupts and/or OSUninterruptibleSpinLock)");
				while ((r = gspin_try(_lock(spinlock), me)) == GSPIN_BUSY)
					OSYieldThread();
			}
		}
		__OSBoostThread(currentThread);
		spinlock->interruptMask = OSDisableInterrupts();
		return true;
	}

	bool OSUninterruptibleSpinLock_TryAcquire(OSSpinLock* spinlock)
	{
		OSThread_t* currentThread = OSGetCurrentThread();
		const int r = gspin_try(_lock(spinlock), _me(currentThread));
		if (r == GSPIN_BUSY)
			return false;
		if (r == GSPIN_TAKEN)
		{
			__OSBoostThread(currentThread);
			spinlock->interruptMask = OSDisableInterrupts();
		}
		return true;
	}

	bool OSUninterruptibleSpinLock_TryAcquireWithTimeout(OSSpinLock* spinlock, uint64 timeout)
	{
		cemu_assert_debug((timeout >> 63) == 0); // negative?
		OSThread_t* currentThread = OSGetCurrentThread();
		const int first = gspin_try(_lock(spinlock), _me(currentThread));
		if (first == GSPIN_AGAIN)
			return true;
		if (first == GSPIN_BUSY && !_OSSpinLockTake(spinlock, currentThread, true, timeout, false))
			return false;
		if (first == GSPIN_TAKEN)
			__OSBoostThread(currentThread);
		spinlock->interruptMask = OSDisableInterrupts();
		return true;
	}

	bool OSUninterruptibleSpinLock_Release(OSSpinLock* spinlock)
	{
		OSThread_t* currentThread = OSGetCurrentThread();
		const int r = gspin_release(_lock(spinlock), _me(currentThread));
		if (r == GSPIN_NOT_OWNER)
		{
			// the old code restored the interrupts and spun here for good
			cemuLog_logOnce(LogType::APIErrors, "OSUninterruptibleSpinLock_Release(): Lock is not held by the calling thread");
			return false;
		}
		if (r == GSPIN_INNER)
			return true;
		// release spinlock
		OSRestoreInterrupts(spinlock->interruptMask);
		spinlock->interruptMask = 1;
		gspin_give(_lock(spinlock), _me(currentThread));
		__OSDeboostThread(currentThread);
		return true;
	}

	void InitializeSpinlock()
	{
		cafeExportRegister("coreinit", OSInitSpinLock, LogType::Placeholder);
		cafeExportRegister("coreinit", OSAcquireSpinLock, LogType::Placeholder);
		cafeExportRegister("coreinit", OSTryAcquireSpinLock, LogType::Placeholder);
		cafeExportRegister("coreinit", OSTryAcquireSpinLockWithTimeout, LogType::Placeholder);
		cafeExportRegister("coreinit", OSReleaseSpinLock, LogType::Placeholder);

		cafeExportRegister("coreinit", OSUninterruptibleSpinLock_Acquire, LogType::Placeholder);
		cafeExportRegister("coreinit", OSUninterruptibleSpinLock_TryAcquire, LogType::Placeholder);
		cafeExportRegister("coreinit", OSUninterruptibleSpinLock_TryAcquireWithTimeout, LogType::Placeholder);
		cafeExportRegister("coreinit", OSUninterruptibleSpinLock_Release, LogType::Placeholder);
	}
#pragma endregion
}
