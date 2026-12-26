// Flat calls into the old coroutines (oracle_wrap.cpp) for
// coroutine_test.cpp
#pragma once
#include <stdint.h>

struct oracle_regs_t
{
	uint32_t gpr[32];
	uint64_t fpr[64]; // ps0, ps1 of each
	uint32_t lr, cr, gqr1;
};

void oracle_set_base(uint8_t* base);
void oracle_save(uint32_t co, const oracle_regs_t* r);
void oracle_load(uint32_t co, oracle_regs_t* r);
void oracle_init(uint32_t co, uint32_t lr, uint32_t sp);
