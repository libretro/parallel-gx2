// The old guest printf (oracle_printf.inc, from coreinit_Misc.cpp) and its
// va_list (oracle_va.inc, from OSCommon.h) in namespace oracle over the
// core's precompiled header, the log stood in for to keep the console's
// lines, and flat calls into them by guest address for printf_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

static std::string s_flushed;

namespace oracle
{
#include "oracle_va.inc"
	namespace coreinit
	{
		template<typename... T>
		bool cemuLog_log(LogType, const char*, T&&...) { return false; }
		inline bool cemuLog_log(LogType, const char*, std::string_view name, std::string_view line)
		{
			s_flushed.append(name);
			s_flushed.push_back('|');
			s_flushed.append(line);
			s_flushed.push_back('\n');
			return false;
		}
#include "oracle_printf.inc"
	}
}

void oracle_set_base(uint8_t* base) { memory_base = base; }

uint32_t oracle_va_arg(uint32_t va, int type)
{
	void* r = oracle::_ppc_va_arg((oracle::ppc_va_list*)(memory_base + va), (oracle::ppc_va_type)type);
	return (uint32_t)((uint8_t*)r - memory_base);
}

int32_t oracle_format(uint32_t fmt, char* out, int32_t max, uint32_t va)
{
	return oracle::coreinit::ppc_vprintf((const char*)(memory_base + fmt), out, max, (oracle::ppc_va_list*)(memory_base + va));
}

void oracle_console(const char* msg, int32_t len)
{
	oracle::coreinit::WriteCafeConsole(oracle::coreinit::CafeLogType::OSCONSOLE, msg, len);
}

std::string oracle_take_flushed()
{
	std::string r;
	r.swap(s_flushed);
	return r;
}
