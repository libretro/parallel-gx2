// coreinit's thread queues in C (src/Cafe/OS/libs/coreinit/guest_queue.c)
// against the C++ they replace (oracle_wrap.cpp): random adds at the tail
// and by priority (ties among them), removes and takes of 48 threads on
// four queues through four of their links, to the same bytes; and
// what the old one let through - a thread removed that was not in the
// queue emptied it, one added again at its head or tail looped it -
// changing nothing.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/guest_queue.h"
}

enum : uint32_t
{
	THREADS = 48, THREAD_SIZE = 0x680, THREAD0 = 0x10000,
	QUEUES = 4, QUEUE0 = 0x1000,
	ARENA = THREAD0 + THREADS * THREAD_SIZE
};
static const uint32_t links[4] = { 0x344, 0x34C, 0x360, 0x38C };
alignas(8) static uint8_t g_a[ARENA];
alignas(8) static uint8_t g_b[ARENA];
static unsigned g_checks, g_fail;
static uint64_t g_rng = 0xBB67AE8584CAA73Bull;

static uint32_t rnd()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (uint32_t)(g_rng >> 16);
}

static void check(bool ok, const char* what, uint32_t x = 0)
{
	g_checks++;
	if (!ok)
	{
		if (g_fail < 20)
			printf("FAIL %s %u\n", what, x);
		g_fail++;
	}
}

static void put32(uint8_t* m, uint32_t a, uint32_t v)
{
	m[a] = (uint8_t)(v >> 24);
	m[a + 1] = (uint8_t)(v >> 16);
	m[a + 2] = (uint8_t)(v >> 8);
	m[a + 3] = (uint8_t)v;
}

static uint32_t thread(unsigned i) { return THREAD0 + i * THREAD_SIZE; }
static uint32_t queue(unsigned q) { return QUEUE0 + q * 0x10; }

// which queue each thread's link is on (QUEUES: none); a queue uses one link
static unsigned g_on[4][THREADS];
// a link once added (one never added is stale)
static bool g_used[4][THREADS];

static bool same() { return memcmp(g_a, g_b, ARENA) == 0; }

static void threads()
{
	for (unsigned l = 0; l < 4; l++)
		for (unsigned i = 0; i < THREADS; i++)
			g_on[l][i] = QUEUES;
	// stale links: coreinit does not clear a link before it adds
	for (uint32_t a = THREAD0; a < ARENA; a++)
		g_a[a] = g_b[a] = (uint8_t)rnd();
	for (unsigned i = 0; i < THREADS; i++)
	{
		uint32_t p = rnd() % 8;
		put32(g_a, thread(i) + GQ_THREAD_PRIORITY, p);
		put32(g_b, thread(i) + GQ_THREAD_PRIORITY, p);
	}
	for (unsigned t = 0; t < 200000; t++)
	{
		unsigned l = rnd() % 4, q = l, i = rnd() % THREADS;
		uint32_t th = thread(i), lk = links[l];
		unsigned op = rnd() % 10;
		if (op < 3 && g_on[l][i] == QUEUES)
		{
			oracle_add(queue(q), th, lk);
			check(gq_add(g_b, queue(q), th, lk), "add taken");
			g_on[l][i] = q;
			g_used[l][i] = true;
		}
		else if (op < 6 && g_on[l][i] == QUEUES)
		{
			// priorities change while off a queue (and some while on: the
			// walk takes them as they are)
			if (rnd() % 4 == 0)
			{
				uint32_t p = (uint32_t)((int32_t)(rnd() % 9) - 2);
				put32(g_a, th + GQ_THREAD_PRIORITY, p);
				put32(g_b, th + GQ_THREAD_PRIORITY, p);
			}
			oracle_add_by_priority(queue(q), th, lk);
			check(gq_add_by_priority(g_b, queue(q), th, lk, GQ_THREAD_PRIORITY), "add by priority taken");
			g_on[l][i] = q;
			g_used[l][i] = true;
		}
		else if (op < 8 && g_on[l][i] == q)
		{
			oracle_remove(queue(q), th, lk);
			check(gq_remove(g_b, queue(q), th, lk), "remove taken");
			g_on[l][i] = QUEUES;
		}
		else if (op == 8)
		{
			uint32_t ta = oracle_take(queue(q), lk);
			uint32_t tb = gq_take_first(g_b, queue(q), lk);
			check(ta == tb, "take", ta);
			if (ta)
				g_on[l][(ta - THREAD0) / THREAD_SIZE] = QUEUES;
		}
		else if (op == 9 && rnd() % 16 == 0)
		{
			uint32_t p = (uint32_t)((int32_t)(rnd() % 9) - 2);
			put32(g_a, th + GQ_THREAD_PRIORITY, p);
			put32(g_b, th + GQ_THREAD_PRIORITY, p);
		}
		if (!same())
		{
			check(false, "queues", t);
			return;
		}
		for (unsigned k = 0; k < THREADS && t % 64 == 0; k++)
			if (g_used[l][k])
				check(gq_holds(g_b, queue(l), thread(k), links[l]) == (g_on[l][k] == l), "holds", k);
	}
	check(true, "queues");
}

static void past_the_old()
{
	const uint32_t q = queue(0), lk = links[0];
	// empty the queue
	while (gq_take_first(g_b, q, lk))
		;
	gq_add(g_b, q, thread(0), lk);
	gq_add(g_b, q, thread(1), lk);
	gq_add(g_b, q, thread(2), lk);
	// a thread not in it: nothing changes (the old one emptied it)
	put32(g_b, thread(5) + lk, 0);
	put32(g_b, thread(5) + lk + 4, 0);
	memcpy(g_a, g_b, ARENA);
	check(!gq_remove(g_b, q, thread(5), lk) && same(), "remove one not in it");
	// one at its head or tail added again: nothing changes (the old one
	// looped it)
	check(!gq_add(g_b, q, thread(0), lk) && same(), "add the head again");
	check(!gq_add(g_b, q, thread(2), lk) && same(), "add the tail again");
	check(!gq_add_by_priority(g_b, q, thread(2), lk, GQ_THREAD_PRIORITY) && same(), "add the tail by priority again");
	check(gq_holds(g_b, q, thread(1), lk) && !gq_holds(g_b, q, thread(5), lk), "holds");
	check(gq_take_first(g_b, q, lk) == thread(0) && gq_take_first(g_b, q, lk) == thread(1) && gq_take_first(g_b, q, lk) == thread(2) && gq_take_first(g_b, q, lk) == 0, "taken in order");
}

int main()
{
	oracle_set_base(g_a);
	threads();
	past_the_old();
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
