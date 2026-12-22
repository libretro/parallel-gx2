// What the code under test takes from the rest of the core
#include <chrono>
#include <string_view>

#include "Cemu/Logging/CemuLogging.h"

uint64 s_loggingFlagMask = 0;

bool cemuLog_log(LogType type, std::string_view text)
{
	return false;
}

void SetThreadName(const char* name)
{
}
