// The C assembler and disassembler (ppc_asm.c) through ppcAssembler.h, the
// C++ face the patch parser uses, and the old self-test (kat_cases.inc)
// run against them.
#include <cstdio>

#include "Common/precompiled.h"
#include "Cemu/PPCAssembler/ppcAssembler.h"

#include "asm_result.h"

namespace c_side
{
	// the old assembler's range check, which its self-test checks itself
	static bool _CanStoreInteger(uint32 value, uint32 numBits, bool isSigned)
	{
		if (isSigned)
		{
			sint32 storedValue = (sint32)value;
			storedValue <<= (32 - numBits);
			storedValue >>= (32 - numBits);
			return (uint32)storedValue == value;
		}
		uint32 storedValue = value;
		storedValue <<= (32 - numBits);
		storedValue >>= (32 - numBits);
		return storedValue == value;
	}

	static int kat_checks, kat_failures;
#define KAT_CHECK(x) do { kat_checks++; if (!(x)) { kat_failures++; fprintf(stderr, "c kat: %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
#include "kat_cases.inc"
#undef KAT_CHECK
} // namespace c_side

bool c_assemble(const char* text, uint32_t va, bool no_align, asm_result& r)
{
	PPCAssemblerInOut ctx{};
	ctx.virtualAddress = va;
	ctx.forceNoAlignment = no_align;
	r.ok = ppcAssembler_assembleSingleInstruction(text, &ctx);
	r.data.assign(ctx.outputData.begin(), ctx.outputData.end());
	for (auto& it : ctx.list_relocs)
		r.relocs.push_back({(int)it.m_relocType, it.m_expression, it.m_byteOffset, it.m_bitOffset, it.m_bitCount});
	r.error = ctx.errorMsg;
	r.alignment = ctx.alignmentRequirement;
	r.padding = ctx.alignmentPaddingSize;
	r.va_aligned = ctx.virtualAddressAligned;
	return r.ok;
}

void c_disassemble(uint32_t va, uint32_t opcode, dis_result& r)
{
	PPCDisassembledInstruction d;
	ppcAssembler_disassemble(va, opcode, &d);
	r.code = d.ppcAsmCode;
	r.mask = d.operandMask;
	for (int i = 0; i < 5; i++)
		r.op[i] = {d.operand[i].type, d.operand[i].registerIndex, d.operand[i].immU32, d.operand[i].isSignedImm, d.operand[i].immWidth};
	r.hint = d.branchHintBitSet;
}

const char* c_name(uint32_t op)
{
	return ppcAssembler_getInstructionName(op);
}

int c_kat(int* checks)
{
	c_side::kat_checks = c_side::kat_failures = 0;
	c_side::ppcAsmTestDisassembler();
	*checks = c_side::kat_checks;
	return c_side::kat_failures;
}
