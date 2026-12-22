// What VulkanPipelineKey.cpp and VulkanAPI.cpp take from the rest of the core
#include <chrono>
#include <string_view>

#include "Cemu/Logging/CemuLogging.h"
#include "Cafe/HW/Latte/Core/FetchShader.h"

uint64 s_loggingFlagMask = 0;

bool cemuLog_log(LogType type, std::string_view text)
{
	return false;
}

void SetThreadName(const char* name)
{
}


// the replayed draws' fetch shaders are the gate's own; none is in a cache
LatteFetchShader::~LatteFetchShader()
{
}
