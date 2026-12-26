// The guest's MEMList, its heaps' lists and table in C (guest_list.c)
// against the old C++ (oracle_wrap.cpp): the same random calls on two
// arenas holding the same bytes, every result and every byte compared
// after each call; heaps nested at random found by address in both; then
// what the C does where the old code went wrong (an initialised list kept
// the count it had, an index past the last went round to the first again).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <algorithm>

extern "C" {
#include "Cafe/OS/libs/coreinit/guest_list.h"
}
#include "oracle.h"

extern uint8_t* memory_base;

static const uint32_t ARENA = 0x40000;
static uint8_t* A; // the oracle's guest memory
static uint8_t* B; // the C's
static unsigned failures;
static unsigned long long checks;

static uint64_t s_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static bool same_arenas(const char* what, unsigned run, unsigned op)
{
	checks++;
	if (memcmp(A, B, ARENA) == 0)
		return true;
	uint32_t at = 0;
	while (A[at] == B[at])
		at++;
	if (failures++ < 20)
		printf("FAIL %s run %u op %u: guest memory differs at 0x%x (%02x, C %02x)\n", what, run, op, at, A[at], B[at]);
	return false;
}

static void fresh_arenas()
{
	for (uint32_t i = 0; i < ARENA; i += 4)
	{
		const uint32_t v = rnd();
		memcpy(A + i, &v, 4);
	}
	memcpy(B, A, ARENA);
	memory_base = A;
}

static void put16(uint8_t* p, uint16_t v)
{
	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)v;
}

static uint16_t get16(const uint8_t* p)
{
	return (uint16_t)((p[0] << 8) | p[1]);
}

static void put32(uint8_t* p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

enum { LISTS = 4, OBJECTS = 96 };
static const uint32_t LIST_AT = 0x100;    // the list records, 0x10 apart
static const uint32_t OBJECT_AT = 0x1000; // the objects, 0x100 apart

static void list_runs(unsigned runs)
{
	for (unsigned run = 0; run < runs; run++)
	{
		fresh_arenas();
		std::vector<uint32_t> members[LISTS];
		for (unsigned l = 0; l < LISTS; l++)
		{
			// each list its own links in the objects, an odd place among them
			const uint32_t offset = l * 0x20 + (l == 3 ? 1 + rnd() % 3 * 4 : rnd() % 4 * 4);
			const uint32_t list = LIST_AT + l * 0x10;
			// the old init left the count as it was
			put16(A + list + 8, 0);
			oracle_list_init(list, offset);
			mem_list_init(B + list, offset);
		}
		if (!same_arenas("init", run, 0))
			continue;
		for (unsigned op = 1; op <= 400; op++)
		{
			const unsigned l = rnd() % LISTS;
			const uint32_t list = LIST_AT + l * 0x10;
			std::vector<uint32_t>& m = members[l];
			const unsigned r = rnd() % 100;
			if (r < 35)
			{
				uint32_t obj;
				do
					obj = OBJECT_AT + (rnd() % OBJECTS) * 0x100;
				while (std::find(m.begin(), m.end(), obj) != m.end() && m.size() < OBJECTS);
				if (m.size() >= OBJECTS)
					continue;
				if (rnd() % 2)
				{
					oracle_list_append(list, obj);
					mem_list_append(B, B + list, obj);
				}
				else
				{
					oracle_list_prepend(list, obj);
					mem_list_prepend(B, B + list, obj);
				}
				m.push_back(obj);
			}
			else if (r < 60)
			{
				if (m.empty())
					continue;
				const size_t i = rnd() % m.size();
				oracle_list_remove(list, m[i]);
				mem_list_remove(B, B + list, m[i]);
				m.erase(m.begin() + i);
			}
			else if (r < 75)
			{
				const uint32_t obj = m.empty() || rnd() % 4 == 0 ? 0 : m[rnd() % m.size()];
				CHECK(oracle_list_next(list, obj) == mem_list_next(B, B + list, obj), "next");
				CHECK(oracle_list_prev(list, obj) == mem_list_prev(B, B + list, obj), "prev");
			}
			else if (r < 88)
			{
				// within the list: past it the old walk went round again
				if (m.empty())
					continue;
				const uint32_t i = rnd() % m.size();
				CHECK(oracle_list_nth(list, i) == mem_list_nth(B, B + list, i), "nth %u", i);
			}
			else
			{
				const uint32_t obj = OBJECT_AT + (rnd() % OBJECTS) * 0x100;
				CHECK(oracle_list_contains(list, obj) == mem_list_contains(B, B + list, obj), "contains");
			}
			if (!same_arenas("list", run, op))
				break;
		}
		// whole lists walked both ways
		for (unsigned l = 0; l < LISTS; l++)
		{
			const uint32_t list = LIST_AT + l * 0x10;
			CHECK(get16(B + list + 8) == members[l].size(), "count %u of %zu", get16(B + list + 8), members[l].size());
			unsigned n = 0;
			for (uint32_t o = mem_list_next(B, B + list, 0); o; o = mem_list_next(B, B + list, o))
				n++;
			unsigned p = 0;
			for (uint32_t o = mem_list_prev(B, B + list, 0); o; o = mem_list_prev(B, B + list, o))
				p++;
			CHECK(n == members[l].size() && p == n, "walked %u and %u of %zu", n, p, members[l].size());
			CHECK(mem_list_nth(B, B + list, (uint32_t)members[l].size()) == 0, "past the last");
		}
	}
}

// heaps of random ranges, each put in the list of the innermost one holding
// it (as MEMInitHeapBase does), found again by addresses
static void heap_runs(unsigned runs)
{
	const uint32_t top = 0x80;
	for (unsigned run = 0; run < runs; run++)
	{
		fresh_arenas();
		put16(A + top + 8, 0);
		oracle_list_init(top, 4);
		mem_list_init(B + top, 4);
		const unsigned n = 1 + rnd() % 60;
		for (unsigned i = 0; i < n; i++)
		{
			const uint32_t h = OBJECT_AT + i * 0x100;
			uint32_t start = rnd() % 0x100000, end = start + rnd() % 0x40000;
			if (rnd() % 8 == 0)
				end = start;
			// both arenas: the header as the heap base lays it
			for (uint8_t* ar : {A, B})
			{
				put32(ar + h + 0x18, start);
				put32(ar + h + 0x1C, end);
			}
			put16(A + h + 0xC + 8, 0);
			oracle_list_init(h + 0xC, 4);
			mem_list_init(B + h + 0xC, 4);
			// the list it goes in: by its own start, the oracle's answer
			const uint32_t parent_o = oracle_heap_containing(top, start);
			const uint32_t parent_c = mem_heap_containing(B, B + top, start);
			CHECK(parent_o == parent_c, "containing 0x%x: 0x%x, C 0x%x", start, parent_o, parent_c);
			const uint32_t list = parent_c ? parent_c + 0xC : top;
			oracle_list_append(list, h);
			mem_list_append(B, B + list, h);
		}
		if (!same_arenas("heaps", run, 0))
			continue;
		for (unsigned i = 0; i < 300; i++)
		{
			// anywhere, or at a heap's bounds
			uint32_t addr = rnd() % 4 == 0 ? rnd() : rnd() % 0x150000;
			if (rnd() % 2)
			{
				const uint8_t* h = B + OBJECT_AT + (rnd() % n) * 0x100;
				const uint32_t s = (uint32_t)h[0x18] << 24 | (uint32_t)h[0x19] << 16 | (uint32_t)h[0x1A] << 8 | h[0x1B];
				const uint32_t e = (uint32_t)h[0x1C] << 24 | (uint32_t)h[0x1D] << 16 | (uint32_t)h[0x1E] << 8 | h[0x1F];
				const uint32_t pick[4] = {s, e, e - 1, s - 1};
				addr = pick[rnd() % 4];
			}
			const uint32_t o = oracle_heap_containing(top, addr);
			const uint32_t c = mem_heap_containing(B, B + top, addr);
			CHECK(o == c, "heap at 0x%x: 0x%x, C 0x%x", addr, o, c);
		}
	}
}

static void table_runs(unsigned runs)
{
	mem_heap_table_t table;
	memset(&table, 0, sizeof(table));
	std::vector<uint32_t> in;
	for (unsigned i = 0; i < runs; i++)
	{
		const uint32_t heap = OBJECT_AT + (rnd() % 48) * 0x100;
		if (rnd() % 2)
		{
			const bool o = oracle_table_add(heap);
			const bool c = mem_heap_table_add(&table, heap);
			CHECK(o == c, "table add: %d, C %d", o, c);
		}
		else
		{
			const bool o = oracle_table_remove(heap);
			const bool c = mem_heap_table_remove(&table, heap);
			CHECK(o == c, "table remove: %d, C %d", o, c);
		}
		uint32_t heaps[MEM_HEAP_TABLE_MAX];
		const unsigned n = oracle_table(heaps);
		CHECK(n == table.count && memcmp(heaps, table.heaps, sizeof(heaps)) == 0, "table: %u heaps, C %u", n, table.count);
	}
}

int main()
{
	uint8_t* a = (uint8_t*)malloc(ARENA + 0x100000);
	uint8_t* b = (uint8_t*)malloc(ARENA + 0x100000);
	A = (uint8_t*)(((uintptr_t)a + 0xFFFFF) & ~(uintptr_t)0xFFFFF);
	B = (uint8_t*)(((uintptr_t)b + 0xFFFFF) & ~(uintptr_t)0xFFFFF);
	list_runs(1500);
	heap_runs(1500);
	table_runs(200000);

	// an initialised list counts from 0
	fresh_arenas();
	memset(B + 0x100, 0x5A, MEM_LIST_SIZE);
	mem_list_init(B + 0x100, 0x12345);
	CHECK(get16(B + 0x108) == 0 && get16(B + 0x10A) == 0x2345, "init: count %u offset 0x%x", get16(B + 0x108), get16(B + 0x10A));
	// an index past the last is none, not the first again
	mem_list_append(B, B + 0x100, 0x2000);
	mem_list_append(B, B + 0x100, 0x3000);
	CHECK(mem_list_nth(B, B + 0x100, 1) == 0x3000 && mem_list_nth(B, B + 0x100, 2) == 0 && mem_list_nth(B, B + 0x100, 3) == 0, "nth past the last");

	free(a);
	free(b);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
