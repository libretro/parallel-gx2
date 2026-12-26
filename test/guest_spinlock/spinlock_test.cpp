// The guest's OSSpinLock in C (guest_spinlock.c): taken, taken again by its
// owner and counted, refused to another, given back only by its owner (the
// old release spun for good when another's), the record as the console has
// it; then four threads taking it a hundred thousand times each around a
// count only the holder changes, none lost (and, under ThreadSanitizer, no
// race).
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <thread>
#include <vector>
#include <atomic>

extern "C" {
#include "Cafe/OS/libs/coreinit/guest_spinlock.h"
}

static unsigned failures;
static unsigned long long checks;

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

alignas(4) static uint8_t s_lock[GSPIN_SIZE];
static unsigned long s_count; // changed only by the lock's holder
static std::atomic<int> s_stuck; // a take that never came: the lock lost

int main()
{
	alignas(4) uint8_t l[GSPIN_SIZE];
	memset(l, 0xEE, sizeof(l));
	gspin_init(l, 0x10203040);
	CHECK(be32(l) == 0 && be32(l + 4) == 0x10203040 && be32(l + 8) == 0 && be32(l + 12) == 1, "the record");
	const uint32_t A = 0x11110000, B = 0x22220000;
	CHECK(gspin_try(l, A) == GSPIN_TAKEN && gspin_owner(l) == A && be32(l) == A, "taken");
	CHECK(gspin_try(l, B) == GSPIN_BUSY, "another's");
	CHECK(gspin_try(l, A) == GSPIN_AGAIN && gspin_try(l, A) == GSPIN_AGAIN && be32(l + 8) == 2, "taken again, counted");
	CHECK(gspin_release(l, B) == GSPIN_NOT_OWNER && be32(l + 8) == 2 && gspin_owner(l) == A, "not another's to give back");
	CHECK(gspin_release(l, A) == GSPIN_INNER && gspin_release(l, A) == GSPIN_INNER && be32(l + 8) == 0, "the inner takes back");
	CHECK(gspin_release(l, A) == GSPIN_LAST && gspin_owner(l) == A, "the last, not given yet");
	gspin_give(l, A);
	CHECK(gspin_owner(l) == 0 && gspin_release(l, A) == GSPIN_NOT_OWNER, "given back, then not the owner's");
	CHECK(gspin_try(l, B) == GSPIN_TAKEN && gspin_owner(l) == B, "the other's now");

	const unsigned threads = 4, each = 100000;
	gspin_init(s_lock, 0x1000);
	static std::atomic<int> ready, go;
	std::vector<std::thread> t;
	for (unsigned k = 0; k < threads; k++)
		t.emplace_back([k] {
			const uint32_t me = 0x1000 * (k + 1);
			ready++;
			while (!go.load()) {}
			for (unsigned i = 0; i < each; i++)
			{
				// bounded, so a lock that is lost fails the test rather than hangs it
				unsigned long tries = 0;
				while (gspin_try(s_lock, me) != GSPIN_TAKEN && ++tries < 200000000ul) {}
				if (tries >= 200000000ul)
				{
					s_stuck = 1;
					return;
				}
				// taken again and given back inside, as a title nests them
				gspin_try(s_lock, me);
				const unsigned long c = s_count;
				s_count = c + 1;
				gspin_release(s_lock, me);
				if (gspin_release(s_lock, me) == GSPIN_LAST)
					gspin_give(s_lock, me);
			}
		});
	while (ready.load() != (int)threads) {}
	go = 1;
	for (auto& x : t)
		x.join();
	CHECK(!s_stuck, "a thread never took the lock");
	CHECK(s_count == (unsigned long)threads * each && gspin_owner(s_lock) == 0, "counted %lu of %lu", s_count, (unsigned long)threads * each);

	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
