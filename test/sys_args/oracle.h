// Flat calls into sysapp's old argument walk, title ids and UPIDs
// (oracle_wrap.cpp) for sys_args_test.cpp
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

struct oracle_arg_t
{
	std::string name;
	std::vector<uint8_t> data;
};

// its result, -1 where it stopped the process
int oracle_parse(const uint8_t* data, int32_t size, std::vector<oracle_arg_t>& out);
// ~0 where it stopped the process
uint64_t oracle_title_id(uint32_t app, uint32_t region);
// INT64_MIN where it stopped the process
int64_t oracle_upid(uint64_t titleId);
