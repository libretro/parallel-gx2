// Flat calls into nn_save's old paths (oracle_wrap.cpp) for
// save_path_test.cpp
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

// FSA's path limit
#define ORACLE_PATH_MAX 0x280

bool oracle_own(char* out, uint32_t pid, const char* sub);
// FS_RESULT: 0 success, -6 not found, -0x400 fatal; box 0xFF is no box
int oracle_other(char* out, uint32_t box, uint64_t title, uint32_t pid, const char* sub);
void oracle_title_dirs(uint64_t title, std::vector<std::string>& made);
