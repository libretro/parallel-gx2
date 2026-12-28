// nn_save's old paths (oracle_save.inc, from nn_save.cpp) in namespace
// oracle over the core's precompiled header, ACP's application box and the
// directory maker stood in for, and flat calls into them for
// save_path_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

#define SAVE_MAX_PATH_SIZE (ORACLE_PATH_MAX)

static uint32 s_box;
static std::vector<std::string>* s_made;

namespace oracle
{
	enum class FS_RESULT { SUCCESS = 0, NOT_FOUND = -6, FATAL_ERROR = -0x400 };
	namespace acp
	{
		enum class ACPStatus { SUCCESS = 0, FAIL = -1 };
		inline ACPStatus ACPGetApplicationBox(uint32be* box, uint64) { *box = s_box; return s_box == 0xFF ? ACPStatus::FAIL : ACPStatus::SUCCESS; }
	}
	inline void cemu_assert_unimplemented() {}
	inline void cemu_assert_suspicious() {}
	constexpr sint32 FSC_STATUS_FILE_NOT_FOUND = -1;
	inline void fsc_createDir(const char* p, sint32*) { s_made->push_back(p); }
	inline uint32 GetTitleIdHigh(uint64 t) { return (uint32)(t >> 32); }
	inline uint32 GetTitleIdLow(uint64 t) { return (uint32)t; }
#include "oracle_save.inc"
}

bool oracle_own(char* out, uint32_t pid, const char* sub) { return oracle::GetAbsoluteFullPath(pid, sub, out); }

int oracle_other(char* out, uint32_t box, uint64_t title, uint32_t pid, const char* sub)
{
	s_box = box;
	return (int)oracle::GetAbsoluteFullPathOtherApplication(pid, title, sub, out);
}

void oracle_title_dirs(uint64_t title, std::vector<std::string>& made)
{
	s_made = &made;
	oracle::oracle_title_dirs(title, made);
}
