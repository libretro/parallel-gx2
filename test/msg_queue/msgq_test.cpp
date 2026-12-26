// The ring of the guest's message queue in C (msg_queue.c) against the old
// C++ (oracle_wrap.cpp): queues of random sizes and places sent to, at the
// back and the front, peeked at and received from by the same calls on two
// arenas holding the same bytes, every message and every byte compared
// after each call; then a queue of no messages, which the old code would
// have divided by.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

extern "C" {
#include "Cafe/OS/libs/coreinit/msg_queue.h"
}
#include "oracle.h"

extern uint8_t* memory_base;

static const uint32_t ARENA = 0x10000;
static uint8_t A[ARENA]; // the oracle's guest memory
static uint8_t B[ARENA]; // the C's
static unsigned failures;
static unsigned long long checks;

static uint64_t s_rng = 0x2545F4914F6CDD1Dull;
static uint32_t rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

int main()
{
	unsigned messages = 0;
	for (unsigned run = 0; run < 20000; run++)
	{
		for (uint32_t i = 0; i < ARENA; i++)
			A[i] = B[i] = (uint8_t)rnd();
		memory_base = A;
		const uint32_t q = 0x100 + rnd() % 0x40 * 4;
		const uint32_t count = 1 + rnd() % (rnd() % 4 == 0 ? 200 : 8);
		const uint32_t array = 0x1000 + rnd() % 0x100 * 4;
		const uint32_t user = rnd() % 2 ? 0 : 0x8000 + rnd() % 0x1000;
		oracle_msgq_init(q, array, count, user);
		msgq_init(B + q, array, count, user);
		CHECK(memcmp(A, B, ARENA) == 0, "init");
		uint32_t used = 0;
		for (unsigned op = 0; op < 200; op++)
		{
			uint8_t m[16], mo[16], mc[16];
			for (int k = 0; k < 16; k++)
				m[k] = (uint8_t)rnd();
			memset(mo, 0xEE, 16);
			memset(mc, 0xEE, 16);
			const unsigned r = rnd() % 100;
			if (r < 45)
			{
				// blocking only where nothing would wait
				const bool high = rnd() % 3 == 0;
				const uint32_t flags = (high ? 2 : 0) | (used < count && rnd() % 2 ? 1 : 0);
				const int32_t so = oracle_msgq_send(q, m, flags);
				const bool sc = !msgq_full(B + q) && msgq_put(B, B + q, m, high);
				CHECK((so != 0) == sc, "send: %d, C %d", so, sc);
				used += sc;
				messages += sc;
			}
			else if (r < 85)
			{
				const uint32_t flags = used > 0 && rnd() % 2 ? 1 : 0;
				const bool ro = oracle_msgq_receive(q, mo, flags);
				const bool rc = msgq_take(B, B + q, mc);
				CHECK(ro == rc && memcmp(mo, mc, 16) == 0, "receive: %d, C %d", ro, rc);
				used -= rc;
			}
			else
			{
				const bool with = rnd() % 4 != 0;
				const bool po = oracle_msgq_peek(q, with ? mo : nullptr);
				const bool pc = msgq_peek(B, B + q, with ? mc : nullptr);
				CHECK(po == pc && memcmp(mo, mc, 16) == 0, "peek: %d, C %d", po, pc);
			}
			CHECK(memcmp(A, B, ARENA) == 0, "run %u op %u: guest memory differs", run, op);
			if (failures > 20)
				break;
		}
	}

	// a queue of no messages: full to a send, nothing to take
	uint8_t m[16] = {1};
	msgq_init(B + 0x100, 0x1000, 0, 0);
	CHECK(msgq_full(B + 0x100) && !msgq_put(B, B + 0x100, m, true) && !msgq_put(B, B + 0x100, m, false), "no messages: send");
	B[0x100 + 0x3B] = 1; // a count of 1 the guest wrote
	CHECK(!msgq_take(B, B + 0x100, m), "no messages: take");

	printf("%u messages sent\n", messages);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
