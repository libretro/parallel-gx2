// The guest's calendar in C (os_calendar.c) against the old C++
// (oracle_wrap.cpp): records of any values to ticks, and ticks of 2000 on to
// records, compared byte for byte; then every day from 2,600 years before
// 2000 to 2,600 after against a proleptic Gregorian calendar worked out
// apart (days_to_civil), there and back, and some known times. The old code
// took a time before 2000 for one some 9,400 years on.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

extern "C" {
#include "Cafe/OS/libs/coreinit/os_calendar.h"
}

uint64_t oracle_to_ticks(const uint8_t* cal);
void oracle_to_calendar(uint64_t ticks, uint8_t* cal);

static unsigned failures;
static unsigned long long checks;

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint64_t s_rng = 0x2545F4914F6CDD1Dull;
static uint64_t rnd64()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return s_rng;
}
static uint32_t rnd() { return (uint32_t)(rnd64() >> 16); }

static uint32_t get(const uint8_t* cal, unsigned at)
{
	return ((uint32_t)cal[at] << 24) | ((uint32_t)cal[at + 1] << 16) | ((uint32_t)cal[at + 2] << 8) | cal[at + 3];
}

static void put(uint8_t* cal, unsigned at, uint32_t v)
{
	cal[at] = (uint8_t)(v >> 24);
	cal[at + 1] = (uint8_t)(v >> 16);
	cal[at + 2] = (uint8_t)(v >> 8);
	cal[at + 3] = (uint8_t)v;
}

static uint32_t field(uint32_t range)
{
	switch (rnd() % 4)
	{
	case 0: return rnd();
	case 1: return rnd() % 100 - 50;
	default: return rnd() % range;
	}
}

// Howard Hinnant's days_from_civil, the other way: 1970-01-01 is day 0
static void days_to_civil(int64_t z, int64_t* y, unsigned* m, unsigned* d)
{
	z += 719468;
	const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
	const unsigned doe = (unsigned)(z - era * 146097);
	const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const unsigned mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = yoe + era * 400 + (*m <= 2);
}

static bool leap(int64_t y)
{
	return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

int main()
{
	const int64_t CLOCK = OS_TIMER_CLOCK;
	uint8_t a[OS_CALENDAR_SIZE], b[OS_CALENDAR_SIZE];

	// records to ticks, any values
	for (unsigned i = 0; i < 1000000; i++)
	{
		put(a, 0x00, field(60));
		put(a, 0x04, field(60));
		put(a, 0x08, field(24));
		put(a, 0x0C, 1 + field(31));
		put(a, 0x10, field(12));
		put(a, 0x14, rnd() % 4 == 0 ? rnd() : rnd() % 8000);
		put(a, 0x18, rnd());
		put(a, 0x1C, rnd());
		put(a, 0x20, field(1000));
		put(a, 0x24, field(1000));
		const uint64_t o = oracle_to_ticks(a), c = os_calendar_to_ticks(a);
		CHECK(o == c, "to ticks, year %d: 0x%llx, C 0x%llx", (int)get(a, 0x14), (unsigned long long)o, (unsigned long long)c);
	}

	// ticks of 2000 on to records
	for (unsigned i = 0; i < 1000000; i++)
	{
		uint64_t t;
		switch (rnd() % 4)
		{
		case 0: t = rnd64() >> 1; break;
		case 1: t = rnd64() % ((uint64_t)CLOCK * 86400 * 366 * 50); break;
		case 2: t = (uint64_t)CLOCK * 86400 * (rnd() % 200000) + rnd() % 3 - 1; break;
		default: t = rnd64() % ((uint64_t)CLOCK * 86400 * 3); break;
		}
		if (t >> 63)
			t = 0;
		for (unsigned k = 0; k < OS_CALENDAR_SIZE; k++)
			a[k] = b[k] = (uint8_t)rnd();
		oracle_to_calendar(t, a);
		os_ticks_to_calendar(t, b);
		CHECK(memcmp(a, b, OS_CALENDAR_SIZE) == 0, "to calendar 0x%llx: %d-%d-%d, C %d-%d-%d", (unsigned long long)t,
			(int)get(a, 0x14), (int)get(a, 0x10), (int)get(a, 0x0C), (int)get(b, 0x14), (int)get(b, 0x10), (int)get(b, 0x0C));
	}

	// every day of 5,200 years, at a random time of it, against the calendar worked out apart
	const int64_t days_1970_to_2000 = 10957;
	for (int64_t day = -950000; day <= 950000; day++)
	{
		const int64_t sec = rnd() % 86400;
		const int64_t sub = rnd() % CLOCK;
		const int64_t ticks = (day * 86400 + sec) * CLOCK + sub;
		os_ticks_to_calendar((uint64_t)ticks, b);
		int64_t y;
		unsigned m, d;
		days_to_civil(day + days_1970_to_2000, &y, &m, &d);
		static const unsigned before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
		const unsigned yday = before[m - 1] + d - 1 + (m > 2 && leap(y));
		const unsigned wday = (unsigned)(((day % 7) + 7 + 6) % 7);
		const bool ok = (int32_t)get(b, 0x14) == y && get(b, 0x10) == m - 1 && get(b, 0x0C) == d
			&& get(b, 0x1C) == yday && get(b, 0x18) == wday
			&& get(b, 0x08) == sec / 3600 && get(b, 0x04) == sec / 60 % 60 && get(b, 0x00) == sec % 60
			&& get(b, 0x20) == (uint32_t)(sub * 1000 / CLOCK % 1000) && get(b, 0x24) == (uint32_t)(sub * 1000000 / CLOCK % 1000);
		CHECK(ok, "day %lld: %d-%d-%d (yday %u wday %u), C %d-%d-%d (yday %u wday %u)", (long long)day, (int)y, m - 1, d,
			yday, wday, (int)get(b, 0x14), (int)get(b, 0x10), (int)get(b, 0x0C), get(b, 0x1C), get(b, 0x18));
		// and back, to the microsecond the record holds, from year 0 (the
		// console's sum, kept, takes the year unsigned)
		if (y < 0)
			continue;
		const int64_t back = (int64_t)os_calendar_to_ticks(b);
		const int64_t us_ticks = (int64_t)(sub * 1000000 / CLOCK);
		const int64_t lost = sub - (us_ticks / 1000 * CLOCK / 1000 + us_ticks % 1000 * CLOCK / 1000000);
		CHECK(back == ticks - lost, "day %lld back: %lld, C %lld", (long long)day, (long long)(ticks - lost), (long long)back);
	}

	// known times
	os_ticks_to_calendar(0, b);
	CHECK(get(b, 0x14) == 2000 && get(b, 0x10) == 0 && get(b, 0x0C) == 1 && get(b, 0x18) == 6 && get(b, 0x08) == 0, "2000-01-01");
	os_ticks_to_calendar((uint64_t)-1, b);
	CHECK(get(b, 0x14) == 1999 && get(b, 0x10) == 11 && get(b, 0x0C) == 31 && get(b, 0x18) == 5 && get(b, 0x1C) == 364
		&& get(b, 0x08) == 23 && get(b, 0x04) == 59 && get(b, 0x00) == 59 && get(b, 0x20) == 999 && get(b, 0x24) == 999, "1999-12-31 23:59:59.999999");
	os_ticks_to_calendar((uint64_t)(-(int64_t)86400 * CLOCK), b);
	CHECK(get(b, 0x14) == 1999 && get(b, 0x10) == 11 && get(b, 0x0C) == 31 && get(b, 0x08) == 0 && get(b, 0x00) == 0, "1999-12-31 00:00");
	os_ticks_to_calendar(0x8000000000000000ull, b);
	CHECK((int32_t)get(b, 0x14) < 2000 - 4000, "the earliest time: %d", (int)get(b, 0x14));
	os_ticks_to_calendar(0x7FFFFFFFFFFFFFFFull, b);
	CHECK(get(b, 0x14) > 2000 + 4000, "the latest time: %d", (int)get(b, 0x14));
	memset(a, 0, sizeof(a));
	put(a, 0x14, 2024);
	put(a, 0x10, 1);
	put(a, 0x0C, 29);
	put(a, 0x08, 12);
	const uint64_t leap_day = os_calendar_to_ticks(a);
	os_ticks_to_calendar(leap_day, b);
	CHECK(get(b, 0x14) == 2024 && get(b, 0x10) == 1 && get(b, 0x0C) == 29 && get(b, 0x18) == 4 && get(b, 0x1C) == 59, "2024-02-29, a Thursday");

	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
