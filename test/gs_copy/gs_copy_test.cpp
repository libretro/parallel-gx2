// A geometry shader's copy shader parsed in C (src/Cafe/HW/Latte/Core/
// gs_copy_parse.c) against Cemu's C++ as it was (oracle_gs.inc): random
// programs of every control flow instruction it takes and others - exports
// of every swizzle and burst, fetch clauses of fetches and other
// instructions, stream writes past the limit, ALU clauses, programs ended
// early - parse to the same result, parameters, exports and stream writes,
// and the export of each offset is found alike. A fetch clause past the
// program's end, which the C++ read past, is refused.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include "Cafe/HW/Latte/Core/gs_copy_parse.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x2545F4914F6CDD1Dull;
static uint32_t Rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

static void Put(std::vector<uint8_t>& p, uint32_t at, uint32_t w)
{
	memcpy(p.data() + at, &w, 4);
}

static uint32_t Cf(uint32_t inst, uint32_t count, bool end, uint32_t low)
{
	const uint32_t c = count - 1;
	return (inst << 23) | ((end ? 1u : 0u) << 21) | (((c >> 3) & 1) << 19) | ((c & 7) << 10) | low;
}

struct Program
{
	std::vector<uint8_t> bytes;
	uint32_t size;
	bool past; // a fetch clause past the end
};

static Program Make()
{
	Program pr;
	const uint32_t cfs = Rnd() % 8 == 0 ? 100 + Rnd() % 200 : 1 + Rnd() % 24;
	const uint32_t clauseWords = (Rnd() % 32) * 4; // clause instructions of 16 bytes
	pr.size = cfs * 8 + clauseWords * 4;
	pr.past = false;
	pr.bytes.assign(pr.size + 16, 0);
	const uint32_t clauseAt = cfs; // in 8-byte units
	const uint32_t clauseCount = clauseWords / 4;
	for (uint32_t i = 0; i < clauseCount; i++)
	{
		const uint32_t at = cfs * 8 + i * 16;
		const bool fetch = Rnd() % 10 != 0;
		const uint32_t buf = Rnd() % 10 ? 0x9F : Rnd() & 0xFF;
		const uint32_t w0 = (fetch ? 0 : 1 + Rnd() % 31) | ((Rnd() % 4) << 5) | (buf << 8) | ((Rnd() & 0xFF) << 16) | (Rnd() & 0xFF000000u);
		const uint32_t gpr = Rnd() % 4 ? Rnd() % 12 : Rnd() & 0x7F;
		const uint32_t w1 = gpr | (Rnd() & ~0x7Fu);
		const uint32_t w2 = (Rnd() % 3 ? (Rnd() % 16) * 16 : Rnd() & 0xFFFF) | (Rnd() & 0xFFFF0000u);
		Put(pr.bytes, at, w0);
		Put(pr.bytes, at + 4, w1);
		Put(pr.bytes, at + 8, w2);
		Put(pr.bytes, at + 12, Rnd());
	}
	for (uint32_t i = 0; i < cfs; i++)
	{
		uint32_t w0 = Rnd(), w1;
		const bool end = Rnd() % 40 == 0 || (i == cfs - 1 && Rnd() % 2);
		const uint32_t r = Rnd() % 100;
		if (r < 20)
		{
			// a fetch clause, within the clauses (or past them)
			uint32_t count = 1 + Rnd() % 16;
			uint32_t first = clauseCount ? Rnd() % clauseCount : 0;
			if (clauseCount && first + count > clauseCount)
				count = clauseCount - first;
			if (!clauseCount || count == 0)
				count = 1;
			w0 = clauseAt + first * 2;
			if (Rnd() % 12 == 0)
				w0 = Rnd() % 3 ? clauseAt + Rnd() % 300 : Rnd();
			w1 = Cf(0x02, count, end, Rnd() & 0x3FF & ~0x3FFu);
		}
		else if (r < 50)
		{
			// an export: the usual swizzle mostly, gl_Position = 0, others
			const uint32_t k = Rnd() % 8;
			uint32_t sel = k < 6 ? (0 | (1 << 3) | (2 << 6) | (3 << 9)) : k == 6 ? 0x924 : Rnd() & 0xFFF;
			const uint32_t base = k == 6 && Rnd() % 2 ? 60 : Rnd() % 4 ? Rnd() % 64 : Rnd() & 0x1FFF;
			w0 = base | ((Rnd() % 4) << 13) | ((Rnd() % 4 ? Rnd() % 12 : Rnd() & 0x7F) << 15) | (Rnd() & 0xFFC00000u);
			w1 = ((Rnd() % 2 ? 0x27u : 0x28u) << 23) | ((end ? 1u : 0u) << 21) | ((Rnd() % 4 ? Rnd() % 3 : Rnd() % 16) << 17) | sel | (Rnd() & 0x1F000);
		}
		else if (r < 65)
		{
			w0 = (Rnd() & 0x1FFF) | ((Rnd() % 4 ? Rnd() % 12 : Rnd() & 0x7F) << 15) | (Rnd() & 0xFFC00000u);
			w1 = ((0x20u + Rnd() % 2) << 23) | ((end ? 1u : 0u) << 21) | (Rnd() & 0x1FFFFF);
		}
		else if (r < 80)
			w1 = ((Rnd() % 2 ? 0x00u : 0x13u) << 23) | ((end ? 1u : 0u) << 21) | (Rnd() & 0x1FFFFF);
		else if (r < 83)
			w1 = ((0x40u + Rnd() % 0x40) << 23) | (Rnd() & 0x7FFFFF); // ALU
		else
		{
			uint32_t inst = Rnd() % 0x40;
			if (inst == 0x02)
				inst = 0x03; // any other, a fetch clause above
			w1 = (inst << 23) | ((end ? 1u : 0u) << 21) | (Rnd() & 0x1FFFFF);
		}
		Put(pr.bytes, i * 8, w0);
		Put(pr.bytes, i * 8 + 4, w1);
	}
	// a stream of writes past the limit now and then
	if (Rnd() % 30 == 0 && clauseCount && cfs > 2)
	{
		// the register fetched first, then written again and again
		const uint32_t gpr = Rnd() % 4;
		Put(pr.bytes, cfs * 8, 0x9F << 8);
		Put(pr.bytes, cfs * 8 + 4, gpr);
		Put(pr.bytes, 0, clauseAt);
		Put(pr.bytes, 4, Cf(0x02, 1, false, 0));
		for (uint32_t i = 1; i + 1 < cfs; i++)
		{
			Put(pr.bytes, i * 8, (Rnd() & 0x1FFF) | (gpr << 15));
			Put(pr.bytes, i * 8 + 4, (0x20u << 23) | (Rnd() & 0x1FFFF));
		}
	}
	if (Rnd() % 10 == 0)
		pr.size -= Rnd() % 8; // a size not of whole instructions
	// the walk the parse makes, to the first fetch clause past the end
	for (uint32_t i = 0; i < pr.size / 8; i++)
	{
		uint32_t w0, w1;
		memcpy(&w0, &pr.bytes[i * 8], 4);
		memcpy(&w1, &pr.bytes[i * 8 + 4], 4);
		const uint32_t inst = (w1 >> 23) & 0x7F;
		if (inst >= 0x40)
			break;
		const uint32_t count = (((w1 >> 10) & 7) | (((w1 >> 19) & 1) << 3)) + 1;
		if (inst == 0x02 && (uint64_t)w0 * 8 + (uint64_t)count * 16 > pr.size)
		{
			pr.past = true;
			break;
		}
		if ((w1 >> 21) & 1)
			break;
	}
	return pr;
}

static uint32_t s_full; // parses that filled the stream writes

// whether the clause past the end is reached before the parse stops: run
// the C to find out, it refusing exactly there
static void One(uint32_t& parsed, uint32_t& refused, uint32_t& pastRefused, uint64_t& params, uint64_t& writes)
{
	Program pr = Make();
	gs_copy_shader_t c;
	memset(&c, 0xA5, sizeof(c));
	const int r = gs_copy_parse(&c, pr.bytes.data(), pr.size, NULL);
	CHECK(r != GS_COPY_PAST_PROGRAM || pr.past);
	CHECK(r != GS_COPY_OK || !pr.past);
	if (r == GS_COPY_PAST_PROGRAM)
	{
		pastRefused++;
		return;
	}
	gs_copy_shader_t o;
	memset(&o, 0, sizeof(o));
	const bool ok = oracle_parse(&o, pr.bytes.data(), pr.size);
	CHECK(ok == (r == GS_COPY_OK));
	if (r == GS_COPY_OK)
		parsed++;
	else
		refused++;
	CHECK(c.num_params == o.num_params);
	for (int32_t i = 0; i < c.num_params && i < o.num_params; i++)
	{
		CHECK(c.params[i].offset == o.params[i].offset);
		CHECK(c.params[i].gpr == o.params[i].gpr);
		CHECK(c.params[i].export_param == o.params[i].export_param);
		CHECK(c.params[i].export_type == o.params[i].export_type);
	}
	CHECK(c.num_writes == o.num_writes);
	for (uint32_t i = 0; i < c.num_writes && i < o.num_writes; i++)
	{
		CHECK(c.writes[i].buffer_index == o.writes[i].buffer_index);
		CHECK(c.writes[i].offset == o.writes[i].offset);
		CHECK(c.writes[i].export_array_base == o.writes[i].export_array_base);
		CHECK(c.writes[i].mem_write_array_size == o.writes[i].mem_write_array_size);
		CHECK(c.writes[i].mem_write_comp_mask == o.writes[i].mem_write_comp_mask);
	}
	if (c.num_writes == GS_COPY_MAX_STREAM_WRITES)
		s_full++;
	params += c.num_params;
	writes += c.num_writes;
	for (uint32_t k = 0; k < 8; k++)
	{
		const uint32_t off = k < 4 && c.num_params > 0 ? c.params[Rnd() % c.num_params].offset : Rnd() % 4 ? (Rnd() % 16) * 16 : Rnd();
		uint32_t ct = 0xEE, cp = 0xEE, ot = 0xDD, op = 0xDD;
		const bool cf = gs_copy_export_by_offset(&c, off, &ct, &cp);
		const bool of = oracle_export(&o, off, &ot, &op);
		CHECK(cf == of);
		if (cf && of)
		{
			CHECK(ct == ot);
			CHECK(cp == op);
		}
	}
}

int main()
{
	uint32_t parsed = 0, refused = 0, past = 0;
	s_full = 0;
	uint64_t params = 0, writes = 0;
	for (uint32_t i = 0; i < 100000 && !s_failed; i++)
		One(parsed, refused, past, params, writes);
	printf("gs_copy: %u parsed, %u refused, %u past the end refused; %llu parameters, %llu stream writes\n", parsed,
		refused, past, (unsigned long long)params, (unsigned long long)writes);
	printf("gs_copy: %u filled the stream writes\n", s_full);
	CHECK(parsed > 1000 && refused > 100 && past > 100 && s_full > 100);

	// a parameter fetched and never exported has no export type left over
	{
		std::vector<uint8_t> p(16 + 16, 0);
		Put(p, 0, 2); // the clause at 16 bytes
		Put(p, 4, (0x02u << 23) | (1u << 21));
		Put(p, 16, 0x9F << 8);
		Put(p, 20, 5);
		Put(p, 24, 0x40);
		gs_copy_shader_t c;
		memset(&c, 0xA5, sizeof(c));
		CHECK(gs_copy_parse(&c, p.data(), (uint32_t)p.size(), NULL) == GS_COPY_OK);
		CHECK(c.num_params == 1 && c.params[0].export_type == 0 && c.params[0].export_param == 0xFF && c.params[0].offset == 0x40 && c.params[0].gpr == 5);
		// one past the end is refused, the last instruction to the byte taken
		CHECK(gs_copy_parse(&c, p.data(), (uint32_t)p.size() - 1, NULL) == GS_COPY_PAST_PROGRAM);
		Put(p, 0, 0x20000002); // wraps round in 32 bits
		CHECK(gs_copy_parse(&c, p.data(), (uint32_t)p.size(), NULL) == GS_COPY_PAST_PROGRAM);
		// an unknown instruction is said
		int unknown = 7;
		Put(p, 0, 0);
		Put(p, 4, (0x31u << 23) | (1u << 21));
		CHECK(gs_copy_parse(&c, p.data(), (uint32_t)p.size(), &unknown) == GS_COPY_OK && unknown == 0x31);
		Put(p, 4, (0x13u << 23) | (1u << 21));
		CHECK(gs_copy_parse(&c, p.data(), (uint32_t)p.size(), &unknown) == GS_COPY_OK && unknown == -1);
	}
	if (s_failed)
	{
		printf("gs_copy_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gs_copy_test: all passed\n");
	return 0;
}
