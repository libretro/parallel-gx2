// The guest's MP task queues in C (mp_queue.c) against the old C++
// (oracle_wrap.cpp): two queues and sixteen tasks put through random runs
// of every call - tasks made, queued, run one at a time and in batches,
// taken off, queues started, stopped, reset and stopped for good - on two
// arenas holding the same bytes, the C driven as coreinit_MPQueue.cpp drives
// it, every answer and every byte compared after each call; every wait
// state against every queue state; then what the C does where the old code
// went wrong (MPDequeTasks wrote 8-byte host pointers into the title's
// array of 4-byte addresses, a batch of 0 ran nothing for good, a count of
// 0 or less taken off moved the queue back).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

extern "C" {
#include "Cafe/OS/libs/coreinit/mp_queue.h"
}
#include "oracle.h"

extern uint8_t* memory_base;

static const uint32_t ARENA = 0x10000;
static uint8_t A[ARENA]; // the oracle's guest memory
static uint8_t B[ARENA]; // the C's
static unsigned failures;
static unsigned long long checks;
static uint64_t c_clock;

static uint64_t s_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

uint32_t oracle_task_function(uint32_t func, uint32_t data, uint32_t size)
{
	return (func * 2654435761u) ^ (data * 40503u) ^ size;
}

static uint32_t rd32(const uint8_t* p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static const uint32_t TASKS = 16;
static const uint32_t TASK_AT = 0x1000;  // 0x40 apart
static const uint32_t QUEUE_AT = 0x2000; // 0x100 apart
static const uint32_t ARRAY_AT = 0x3000; // 0x100 apart

// the C as coreinit_MPQueue.cpp drives it
static void c_run_function(uint32_t task, unsigned core)
{
	const uint64_t start = c_clock++;
	mpq_task_start(B, task, core);
	const uint32_t r = oracle_task_function(rd32(B + task + 0xC), rd32(B + task + 0x10), rd32(B + task + 0x14));
	mpq_task_finish(B, task, r, (int64_t)(c_clock++ - start));
}

static bool c_run_task(uint32_t task, unsigned core)
{
	if (!mpq_run_begin(B, task))
		return false;
	c_run_function(task, core);
	mpq_run_end(B, mpq_task_queue(B, task), 1);
	return true;
}

static bool c_run_tasks(uint32_t q, int granularity, unsigned core)
{
	uint32_t result = 0;
	for (;;)
	{
		const uint32_t state = mpq_state(B, q);
		if (state != MP_TASKQ_RUN)
			return (state & MP_TASKQ_DONE) != 0;
		uint32_t first, n;
		if (!mpq_take(B, q, granularity, &first, &n))
			break;
		for (uint32_t i = first; i < first + n; i++)
		{
			const uint32_t task = mpq_task_at(B, q, i);
			result = rd32(B + task);
			c_run_function(task, core);
		}
		mpq_run_end(B, q, n);
	}
	return result != 0;
}

int main()
{
	unsigned ran = 0;
	for (unsigned run = 0; run < 4000; run++)
	{
		for (uint32_t i = 0; i < ARENA; i++)
			A[i] = B[i] = (uint8_t)rnd();
		memory_base = A;
		oracle_clock = c_clock = rnd();
		// every task made, both queues made
		for (uint32_t t = 0; t < TASKS; t++)
		{
			const uint32_t task = TASK_AT + t * 0x40;
			const uint32_t f = rnd(), d = rnd(), s = rnd();
			oracle_task_init(task, f, d, s);
			mpq_task_init(B, task, f, d, s);
		}
		for (uint32_t k = 0; k < 2; k++)
		{
			const uint32_t size = rnd() % 17;
			oracle_init(QUEUE_AT + k * 0x100, ARRAY_AT + k * 0x100, size);
			mpq_init(B, QUEUE_AT + k * 0x100, ARRAY_AT + k * 0x100, size);
		}
		CHECK(memcmp(A, B, ARENA) == 0, "made");
		for (unsigned op = 0; op < 150; op++)
		{
			const uint32_t q = QUEUE_AT + (rnd() % 2) * 0x100;
			const uint32_t task = TASK_AT + (rnd() % TASKS) * 0x40;
			const unsigned core = rnd() % 3;
			oracle_core = core;
			const unsigned r = rnd() % 100;
			if (r < 4)
			{
				const uint32_t f = rnd(), d = rnd(), s = rnd();
				oracle_task_init(task, f, d, s);
				mpq_task_init(B, task, f, d, s);
			}
			else if (r < 7)
			{
				const uint32_t size = rnd() % 17;
				oracle_init(q, q - QUEUE_AT + ARRAY_AT, size);
				mpq_init(B, q, q - QUEUE_AT + ARRAY_AT, size);
			}
			else if (r < 30)
				CHECK(oracle_enqueue(q, task) == mpq_enqueue(B, q, task), "enqueue");
			else if (r < 38)
				CHECK(oracle_start(q) == mpq_start(B, q), "start");
			else if (r < 42)
				CHECK(oracle_stop(q) == mpq_stop(B, q), "stop");
			else if (r < 45)
			{
				// only with nothing running, as here: the old code waits for it
				if (mpq_running(B, q) == 0)
				{
					oracle_term(q);
					mpq_term(B, q);
				}
			}
			else if (r < 49)
				CHECK(oracle_reset(q) == mpq_reset(B, q), "reset");
			else if (r < 62)
			{
				const bool o = oracle_run_task(task);
				const bool c = c_run_task(task, core);
				CHECK(o == c, "run task: %d, C %d", o, c);
				ran += c;
			}
			else if (r < 72)
			{
				const int g = 1 + rnd() % 5;
				const bool o = oracle_run_tasks(q, g);
				const bool c = c_run_tasks(q, g, core);
				CHECK(o == c, "run tasks by %d: %d, C %d", g, o, c);
			}
			else if (r < 80)
			{
				const uint32_t o = oracle_deque(q);
				const uint32_t c = mpq_state(B, q) == MP_TASKQ_RUN ? mpq_deque(B, q) : 0;
				CHECK(o == c, "deque: 0x%x, C 0x%x", o, c);
			}
			else if (r < 86)
			{
				const int32_t max = 1 + rnd() % 8;
				uint32_t to[256];
				uint8_t tc[256 * 4];
				const uint32_t no = oracle_deque_tasks(q, to, max);
				const uint32_t nc = mpq_state(B, q) == MP_TASKQ_RUN ? mpq_deque_tasks(B, q, tc, max) : 0;
				bool same = no == nc;
				for (uint32_t i = 0; same && i < nc; i++)
					same = to[i] == rd32(tc + i * 4);
				CHECK(same, "deque %d tasks: %u, C %u", max, no, nc);
			}
			else if (r < 92)
			{
				uint8_t io[MP_TASKQ_INFO_SIZE], ic[MP_TASKQ_INFO_SIZE];
				oracle_info(q, io);
				mpq_info(B, q, ic);
				CHECK(memcmp(io, ic, sizeof(io)) == 0, "queue info");
			}
			else if (r < 96)
			{
				uint8_t io[MP_TASK_INFO_SIZE], ic[MP_TASK_INFO_SIZE];
				memset(io, 0xAA, sizeof(io));
				memset(ic, 0xAA, sizeof(ic));
				oracle_task_info(task, io);
				mpq_task_info(B, task, ic);
				CHECK(memcmp(io, ic, sizeof(io)) == 0, "task info");
			}
			else
			{
				// the old wait reads the clock: put back
				const uint32_t ws = rnd() % 32;
				const uint64_t clock = oracle_clock;
				CHECK(oracle_wait_now(q, ws) == mpq_wait_met(mpq_state(B, q), ws), "wait 0x%x", ws);
				oracle_clock = clock;
			}
			CHECK(oracle_clock == c_clock, "clock");
			CHECK(memcmp(A, B, ARENA) == 0, "run %u op %u: guest memory differs", run, op);
			if (failures > 20)
				break;
		}
	}

	// every wait against every state, the old wait without waiting
	memory_base = A;
	for (uint32_t state = 0; state < 64; state++)
		for (uint32_t ws = 0; ws < 64; ws++)
		{
			A[QUEUE_AT + 4] = A[QUEUE_AT + 5] = A[QUEUE_AT + 6] = 0;
			A[QUEUE_AT + 7] = (uint8_t)state;
			CHECK(oracle_wait_now(QUEUE_AT, ws) == mpq_wait_met(state, ws), "wait 0x%x at state 0x%x", ws, state);
		}

	// a queue of three tasks taken off as big-endian addresses, by none,
	// fewer than none, and in a batch of none
	memset(B, 0, ARENA);
	const uint32_t q = QUEUE_AT;
	mpq_init(B, q, ARRAY_AT, 8);
	for (uint32_t t = 0; t < 3; t++)
	{
		mpq_task_init(B, TASK_AT + t * 0x40, 1, 2, 3);
		mpq_enqueue(B, q, TASK_AT + t * 0x40);
	}
	mpq_start(B, q);
	CHECK(c_run_tasks(q, 0, 1) && mpq_state(B, q) == MP_TASKQ_DONE, "a batch of 0 runs one at a time");
	CHECK(mpq_reset(B, q) && mpq_start(B, q), "reset");
	CHECK(c_run_tasks(q, -3, 1) && mpq_state(B, q) == MP_TASKQ_DONE, "a batch of less than 0 runs one at a time");
	CHECK(mpq_reset(B, q) && mpq_start(B, q), "reset");
	uint8_t out[16 * 4];
	memset(out, 0xEE, sizeof(out));
	CHECK(mpq_deque_tasks(B, q, out, 0) == 0 && mpq_deque_tasks(B, q, out, -5) == 0, "none taken off");
	CHECK(mpq_deque_tasks(B, q, out, 2) == 2 && rd32(out) == TASK_AT && rd32(out + 4) == TASK_AT + 0x40 && rd32(out + 8) == 0xEEEEEEEE,
		"two taken off as 4-byte addresses");
	CHECK(mpq_deque(B, q) == TASK_AT + 0x80 && mpq_deque(B, q) == 0, "the third, then none");

	// stopped while a task runs: stopping, no other task begins, stopped
	// once it ends; nothing taken off a queue not running
	CHECK(mpq_stop(B, q) && mpq_reset(B, q) && mpq_start(B, q), "reset");
	CHECK(mpq_run_begin(B, TASK_AT) && mpq_run_begin(B, TASK_AT + 0x40) && mpq_stop(B, q) && mpq_state(B, q) == MP_TASKQ_STOPPING, "stopping");
	CHECK(!mpq_run_begin(B, TASK_AT + 0x80), "no task begins while stopping");
	CHECK(mpq_deque(B, q) == 0, "nothing taken off a stopping queue");
	mpq_run_end(B, q, 1);
	CHECK(mpq_state(B, q) == MP_TASKQ_STOPPING, "stopping while one still runs");
	mpq_run_end(B, q, 1);
	CHECK(mpq_state(B, q) == MP_TASKQ_STOP && mpq_running(B, q) == 0, "stopped once the task ended");

	printf("%u tasks run one at a time\n", ran);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
