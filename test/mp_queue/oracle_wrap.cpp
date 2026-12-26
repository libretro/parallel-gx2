// The old MP task queues (oracle_mpq.*, from coreinit_MPQueue.*) in
// namespace oracle over the core's precompiled header, with the lock, the
// clock, the core, the scheduler and the tasks' functions stood in for,
// and flat calls into them by guest address for mpq_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;
uint64_t oracle_clock;
unsigned oracle_core;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		struct OSSpinLock
		{
			uint32be v[4];
		};
		struct OSFastMutex {};
		template<typename T>
		struct SysAllocator
		{
			T* GetPtr() { return nullptr; }
		};
		inline void OSFastMutex_Lock(OSFastMutex*) {}
		inline void OSFastMutex_Unlock(OSFastMutex*) {}
		inline void OSInitSpinLock(OSSpinLock*) {}
		inline uint64 OSGetSystemTime() { return oracle_clock++; }
		inline uint32 OSGetCoreId() { return oracle_core; }
		inline uint32 OSGetCoreCount() { return 3; }
		inline void OSYieldThread() {}
		inline void OSSleepTicks(uint64) {}
		inline void PPCCore_switchToScheduler() {}
		namespace EspressoTime
		{
			inline sint64 ConvertNsToTimerTicks(uint64 ns) { return (sint64)ns; }
		}
		inline uint32 PPCCoreCallback(MEMPTR<void> func, MEMPTR<void> data, uint32be size)
		{
			return oracle_task_function(func.GetMPTR(), data.GetMPTR(), size);
		}
		template<typename... T>
		bool cemuLog_log(T&&...) { return false; }
		inline void cemu_assert_debug(bool) {}
#ifndef PPC_CORE_COUNT
#define PPC_CORE_COUNT 3
#endif
#include "oracle_mpq.h"
	}
#include "oracle_mpq.inc"
}

using namespace oracle::coreinit;

template<typename T> static T* P(uint32_t a) { return a ? (T*)(memory_base + a) : nullptr; }
static uint32_t G(const void* p) { return p ? (uint32_t)((const uint8*)p - memory_base) : 0; }

void oracle_task_init(uint32_t task, uint32_t func, uint32_t data, uint32_t size) { MPInitTask(P<MPTask>(task), P<void>(func), P<void>(data), size); }
bool oracle_run_task(uint32_t task) { return MPRunTask(P<MPTask>(task)); }
void oracle_task_info(uint32_t task, uint8_t* info) { MPGetTaskInfo(P<MPTask>(task), (MPTaskInfo*)info); }
void oracle_init(uint32_t q, uint32_t tasks, uint32_t count) { MPInitTaskQ(P<MPTaskQ>(q), P<MPTask*>(tasks), count); }
bool oracle_enqueue(uint32_t q, uint32_t task) { return MPEnqueTask(P<MPTaskQ>(q), P<MPTask>(task)); }
bool oracle_term(uint32_t q) { return MPTermTaskQ(P<MPTaskQ>(q)); }
void oracle_info(uint32_t q, uint8_t* info) { MPGetTaskQInfo(P<MPTaskQ>(q), (MPTaskQInfo*)info); }
bool oracle_start(uint32_t q) { return MPStartTaskQ(P<MPTaskQ>(q)); }
bool oracle_run_tasks(uint32_t q, int granularity) { return MPRunTasksFromTaskQ(P<MPTaskQ>(q), granularity); }
bool oracle_stop(uint32_t q) { return MPStopTaskQ(P<MPTaskQ>(q)); }
bool oracle_wait_now(uint32_t q, uint32_t wait_state) { return MPWaitTaskQWithTimeout(P<MPTaskQ>(q), wait_state, 0); }
uint32_t oracle_deque(uint32_t q) { return G(MPDequeTask(P<MPTaskQ>(q))); }
uint32_t oracle_deque_tasks(uint32_t q, uint32_t* tasks, int32_t max)
{
	// the old code wrote host pointers into the title's array (of 4-byte
	// guest addresses, and over twice its size): here into one of its own,
	// read back as guest addresses
	MPTask* host[256];
	const uint32 n = MPDequeTasks(P<MPTaskQ>(q), host, max);
	for (uint32 i = 0; i < n && i < 256; i++)
		tasks[i] = G(host[i]);
	return n;
}
bool oracle_reset(uint32_t q) { return MPResetTaskQ(P<MPTaskQ>(q)); }
