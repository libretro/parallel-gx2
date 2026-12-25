// The old assembler (oracle_asm.h, oracle_asm.cpp) in namespace oracle,
// over the core's own headers, and its self-test (kat_cases.inc).
#include "Common/precompiled.h"
#include "Cafe/HW/Espresso/Interpreter/PPCInterpreterInternal.h"
#include "Cemu/ExpressionParser/ExpressionParser.h"

#include <boost/container/small_vector.hpp>
#include <boost/static_string/static_string.hpp>

#include "asm_result.h"

namespace oracle
{
	// its diagnostics, unwanted here
	template<typename... T>
	bool cemuLog_log(T&&...)
	{
		return false;
	}

#include "oracle_asm.h"
#include "oracle_asm.cpp"

	static int kat_checks, kat_failures;
#define KAT_CHECK(x) do { kat_checks++; if (!(x)) { kat_failures++; fprintf(stderr, "oracle kat: %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
#include "kat_cases.inc"
#undef KAT_CHECK
} // namespace oracle

bool oracle_assemble(const char* text, uint32_t va, bool no_align, asm_result& r)
{
	oracle::PPCAssemblerInOut ctx{};
	ctx.virtualAddress = va;
	ctx.forceNoAlignment = no_align;
	try
	{
		r.ok = oracle::ppcAssembler_assembleSingleInstruction(text, &ctx);
	}
	catch (const std::exception&)
	{
		r.threw = true;
		return false;
	}
	r.data.assign(ctx.outputData.begin(), ctx.outputData.end());
	for (auto& it : ctx.list_relocs)
		r.relocs.push_back({(int)it.m_relocType, it.m_expression, it.m_byteOffset, it.m_bitOffset, it.m_bitCount});
	r.error = ctx.errorMsg;
	r.alignment = ctx.alignmentRequirement;
	r.padding = ctx.alignmentPaddingSize;
	r.va_aligned = ctx.virtualAddressAligned;
	return r.ok;
}

void oracle_disassemble(uint32_t va, uint32_t opcode, dis_result& r)
{
	oracle::PPCDisassembledInstruction d;
	oracle::ppcAssembler_disassemble(va, opcode, &d);
	r.code = d.ppcAsmCode;
	r.mask = d.operandMask;
	for (int i = 0; i < 5; i++)
		r.op[i] = {d.operand[i].type, d.operand[i].registerIndex, d.operand[i].immU32, d.operand[i].isSignedImm, d.operand[i].immWidth};
	r.hint = d.branchHintBitSet;
}

const char* oracle_name(uint32_t op)
{
	return oracle::ppcAssembler_getInstructionName(op);
}

int oracle_kat(int* checks)
{
	oracle::kat_checks = oracle::kat_failures = 0;
	oracle::ppcAsmTestDisassembler();
	*checks = oracle::kat_checks;
	return oracle::kat_failures;
}
