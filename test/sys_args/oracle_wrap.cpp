// sysapp's old argument walk, system application title ids and UPIDs
// (oracle_sys.inc, from sysapp.cpp) in namespace oracle over the core's
// precompiled header, its asserts thrown where they stopped the process,
// and flat calls into them for sys_args_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

struct oracle_stop {};

static std::vector<oracle_arg_t>* s_args;
static uint32 s_result;
static uint64 s_titleId;

namespace oracle
{
	inline void cemu_assert(bool c) { if (!c) throw oracle_stop(); }
#undef assert_dbg
#define assert_dbg() throw oracle_stop()
	struct PPCInterpreter_t {};
	inline void osLib_returnFromFunction(PPCInterpreter_t*, uint32 r) { s_result = r; }
#undef ppcDefineParamU64
#define ppcDefineParamU64(name, i) uint64 name = s_titleId
#include "oracle_sys.inc"
#undef ppcDefineParamU64
}

static void collect(oracle::deserializedArg_t* a, void*)
{
	oracle_arg_t r;
	r.name = a->argument;
	r.data.assign(a->data, a->data + a->size);
	s_args->push_back(r);
}

int oracle_parse(const uint8_t* data, int32_t size, std::vector<oracle_arg_t>& out)
{
	s_args = &out;
	try
	{
		return oracle::_deserializeSysArgsEx2((uint8*)data, size, collect, nullptr);
	}
	catch (oracle_stop&)
	{
		return -1;
	}
}

uint64_t oracle_title_id(uint32_t app, uint32_t region)
{
	try
	{
		return oracle::_SYSGetSystemApplicationTitleIdByProdArea(app, region);
	}
	catch (oracle_stop&)
	{
		return ~0ull;
	}
}

int64_t oracle_upid(uint64_t titleId)
{
	oracle::PPCInterpreter_t h;
	s_titleId = titleId;
	try
	{
		oracle::sysappExport_SYSGetUPIDFromTitleID(&h);
	}
	catch (oracle_stop&)
	{
		return INT64_MIN;
	}
	return (int32_t)s_result;
}
