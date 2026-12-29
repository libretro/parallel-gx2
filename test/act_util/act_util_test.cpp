// The account library's slot numbers and bounded strings in C
// (src/Cafe/OS/libs/nn_act/act_util.c) against Cemu's C++ as it was
// (oracle_act.inc): every slot number of an account to the same index, and
// every other (0, past the last), which the C++ took to an index before or
// past the accounts, to the index of no account; the Mii name of random
// Mii data, of every length, to the same big-endian name; and strings
// copied as strcpy did where they fit, cut and terminated where not, from
// nothing to empty.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "Cafe/OS/libs/nn_act/act_util.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0xDA942042E4DD58B5ull;
static uint32_t Rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

int main()
{
	// slots
	uint32_t none = 0;
	for (uint32_t slot = 0; slot < 0x100; slot++)
	{
		const uint32_t i = act_slot_index(slot);
		const int32_t o = oracle_slot_index((uint8_t)slot);
		if (o >= 0 && o < ACT_MAX_ACCOUNTS)
			CHECK(i == (uint32_t)o);
		else
		{
			CHECK(i == ACT_MAX_ACCOUNTS);
			none++;
		}
	}
	CHECK(none == 0x100 - 14); // 1 to 12, 0xFE and 0xFF are accounts
	CHECK(act_slot_index(0) == ACT_MAX_ACCOUNTS && act_slot_index(13) == ACT_MAX_ACCOUNTS);
	CHECK(act_slot_index(12) == 11 && act_slot_index(1) == 0 && act_slot_index(ACT_SLOT_THIS) == 0);
	CHECK(act_slot_index(0x1FE) == ACT_MAX_ACCOUNTS); // the C takes the whole number

	// Mii names
	const uint32_t at = oracle_name_offset();
	for (uint32_t r = 0; r < 200000; r++)
	{
		uint8_t mii[96];
		for (int i = 0; i < 96; i++)
			mii[i] = (uint8_t)Rnd();
		const uint32_t len = Rnd() % 12;
		if (len < 10)
		{
			mii[at + len * 2] = 0;
			mii[at + len * 2 + 1] = 0;
		}
		// zero bytes in the units now and then (a unit is zero only whole)
		if (Rnd() % 3 == 0)
			mii[at + (Rnd() % 10) * 2 + (Rnd() & 1)] = 0;
		uint8_t c[24], o[24];
		memset(c, 0xCC, sizeof(c));
		memset(o, 0xCC, sizeof(o));
		const uint32_t n = act_mii_name(c, mii + at, 10);
		oracle_mii_name(o, mii);
		CHECK(memcmp(c, o, sizeof(c)) == 0);
		CHECK(n <= 10 && c[n * 2] == 0 && c[n * 2 + 1] == 0);
		if (s_failed)
			break;
	}

	// strings
	for (uint32_t r = 0; r < 200000 && !s_failed; r++)
	{
		char src[80], dst[80], ref[80];
		const uint32_t len = Rnd() % 70;
		for (uint32_t i = 0; i < len; i++)
			src[i] = (char)(1 + Rnd() % 255);
		memset(src + len, 0, sizeof(src) - len);
		if (Rnd() % 4 == 0)
			src[Rnd() % 79] = 0;
		const size_t size = Rnd() % 4 == 0 ? Rnd() % 4 : 1 + Rnd() % 70;
		const size_t srcMax = Rnd() % 2 ? 80 : Rnd() % 80;
		memset(dst, 0x5A, sizeof(dst));
		const size_t n = act_copy_str(dst, size, src, srcMax);
		size_t want = strlen(src);
		if (want > srcMax)
			want = srcMax;
		if (size == 0)
		{
			CHECK(n == 0 && (uint8_t)dst[0] == 0x5A);
			continue;
		}
		if (want > size - 1)
			want = size - 1;
		CHECK(n == want);
		CHECK(memcmp(dst, src, n) == 0 && dst[n] == 0);
		CHECK((uint8_t)dst[n + 1] == 0x5A); // nothing past the terminator
		if (strlen(src) + 1 <= size && strlen(src) <= srcMax)
		{
			strcpy(ref, src); // as the C++ copied it, where it fit
			CHECK(strcmp(dst, ref) == 0);
		}
	}
	{
		char dst[4] = {'x', 'x', 'x', 'x'};
		CHECK(act_copy_str(dst, sizeof(dst), NULL, 100) == 0 && dst[0] == 0 && dst[1] == 'x');
		CHECK(act_copy_str(dst, sizeof(dst), "USA", 100) == 3 && strcmp(dst, "USA") == 0);
		CHECK(act_copy_str(dst, 3, "USA", 100) == 2 && strcmp(dst, "US") == 0);
	}
	if (s_failed)
	{
		printf("act_util_test: %d failed\n", s_failed);
		return 1;
	}
	printf("act_util_test: all passed\n");
	return 0;
}
