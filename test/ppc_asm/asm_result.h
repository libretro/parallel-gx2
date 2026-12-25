// What one assembled line or one disassembled opcode came to, alike for the
// old C++ (oracle_wrap.cpp) and the C (kat_c.cpp), for asm_test.cpp to
// compare.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct asm_reloc_result
{
	int type;
	std::string expr;
	uint32_t byte_offset;
	uint8_t bit_offset, bit_count;
};

struct asm_result
{
	bool ok = false;
	bool threw = false; // the old assembler let an exception out
	std::vector<uint8_t> data;
	std::vector<asm_reloc_result> relocs;
	std::string error;
	uint32_t alignment = 0, padding = 0, va_aligned = 0;
};

struct dis_operand_result
{
	uint8_t type;
	uint16_t reg;
	uint32_t imm;
	bool is_signed;
	uint8_t width;
};

struct dis_result
{
	uint32_t code;
	uint8_t mask;
	dis_operand_result op[5];
	bool hint;
};

bool oracle_assemble(const char* text, uint32_t va, bool no_align, asm_result& r);
void oracle_disassemble(uint32_t va, uint32_t opcode, dis_result& r);
const char* oracle_name(uint32_t op);
// the self-test: its failures, its checks counted in *checks
int oracle_kat(int* checks);

bool c_assemble(const char* text, uint32_t va, bool no_align, asm_result& r);
void c_disassemble(uint32_t va, uint32_t opcode, dis_result& r);
const char* c_name(uint32_t op);
int c_kat(int* checks);
