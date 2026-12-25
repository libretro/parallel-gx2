// What the old portal engines (oracle_portals.cpp) were built on, stood in
// for: Cemu's integer names and logging, and a hid_portal that runs each
// command as it is submitted and keeps its answers in order.
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <deque>
#include <optional>
#include <span>

#include <retro_atomic.h>

typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef int16_t sint16;
// read only into locals nothing uses
typedef uint32_t uint32be;

#define cemuLog_log(...) ((void)0)
#define cemuLog_logDebug(...) ((void)0)
#define cemu_assert(x) ((void)0)

namespace oracle
{
	constexpr unsigned HID_PORTAL_REPORT = 64;
	constexpr unsigned HID_PORTAL_SLOTS = 64;
	typedef void (*hid_portal_run_t)(void* ctx, const unsigned char* cmd, unsigned len);

	struct hid_portal_t
	{
		hid_portal_run_t run;
		void* ctx;
		std::deque<std::array<uint8, HID_PORTAL_REPORT>> reports;
	};

	inline bool hid_portal_init(hid_portal_t* p, hid_portal_run_t run, void* ctx)
	{
		p->run = run;
		p->ctx = ctx;
		p->reports.clear();
		return true;
	}
	inline void hid_portal_free(hid_portal_t* p) { p->reports.clear(); }
	inline void hid_portal_close(hid_portal_t*) {}
	inline bool hid_portal_submit(hid_portal_t* p, const unsigned char* cmd, unsigned len)
	{
		unsigned char data[HID_PORTAL_REPORT] = {};
		len = std::min(len, HID_PORTAL_REPORT);
		memcpy(data, cmd, len);
		p->run(p->ctx, data, len);
		return true;
	}
	inline bool hid_portal_report(hid_portal_t* p, const unsigned char* report)
	{
		std::array<uint8, HID_PORTAL_REPORT> r;
		memcpy(r.data(), report, r.size());
		p->reports.push_back(r);
		return true;
	}
	inline bool hid_portal_try_read(hid_portal_t* p, unsigned char* out)
	{
		if (p->reports.empty())
			return false;
		memcpy(out, p->reports.front().data(), HID_PORTAL_REPORT);
		p->reports.pop_front();
		return true;
	}
	inline bool hid_portal_read(hid_portal_t* p, unsigned char* out)
	{
		return hid_portal_try_read(p, out);
	}
} // namespace oracle
