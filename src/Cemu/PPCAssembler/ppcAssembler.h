#pragma once

#include <boost/container/small_vector.hpp>
#include <cstring>
#include <string>
#include <vector>

#include "Cemu/PPCAssembler/ppc_asm.h"

// The assembler of graphic packs' patches is C (ppc_asm.c); this is its
// C++ face for the patch parser.

enum class PPCASM_RELOC
{
	// code
	U32_MASKED_IMM,
	BRANCH_S16,
	BRANCH_S26,
	// data constants
	FLOAT, // 4 byte float data
	DOUBLE, // 8 byte double precision float data
	U32, // 4 byte unsigned integer
	U16, // 2 byte unsigned integer
	U8, // 1 byte unsigned integer

};

static_assert((int)PPCASM_RELOC::U32_MASKED_IMM == PPC_ASM_RELOC_U32_MASKED_IMM && (int)PPCASM_RELOC::BRANCH_S26 == PPC_ASM_RELOC_BRANCH_S26
	&& (int)PPCASM_RELOC::DOUBLE == PPC_ASM_RELOC_DOUBLE && (int)PPCASM_RELOC::U8 == PPC_ASM_RELOC_U8);

struct PPCAssemblerReloc
{
	PPCAssemblerReloc(PPCASM_RELOC relocType, std::string expression, uint32 byteOffset, uint8 bitOffset, uint8 bitCount) : m_relocType(relocType), m_expression(expression), m_byteOffset(byteOffset), m_bitOffset(bitOffset), m_bitCount(bitCount) {};
	PPCASM_RELOC m_relocType;
	std::string m_expression;
	uint32 m_byteOffset;
	uint8 m_bitOffset;
	uint8 m_bitCount;
	bool m_isApplied{};
	bool isApplied() { return m_isApplied; };
	void setApplied() { m_isApplied = true; };
};

struct PPCAssemblerInOut
{
	// in
	uint32 virtualAddress;
	bool forceNoAlignment{}; // if set, alignment will always be set to 1 (even for .align directive!)
	// out
	boost::container::small_vector<uint8, 16> outputData;
	std::vector<PPCAssemblerReloc> list_relocs;
	std::string errorMsg;
	uint32 alignmentRequirement{}; // alignment requirement, 0 if none
	uint32 alignmentPaddingSize{}; // number of bytes to fill with alignment padding before instruction
	uint32 virtualAddressAligned{}; // effective virtualAddress
};

// false with ctx->errorMsg set
inline bool ppcAssembler_assembleSingleInstruction(char const* text, PPCAssemblerInOut* ctx)
{
	const size_t len = strlen(text);
	std::vector<void*> arena((ppc_asm_arena_size(len) + sizeof(void*) - 1) / sizeof(void*));
	ppc_asm_out_t out;
	ppc_asm_out_init(&out, arena.data(), len);
	const bool ok = ppc_asm_assemble(text, len, ctx->virtualAddress, ctx->forceNoAlignment, &out);
	ctx->outputData.assign(out.data, out.data + out.data_len);
	for (unsigned i = 0; i < out.relocs_len; i++)
	{
		const ppc_asm_reloc_t& r = out.relocs[i];
		ctx->list_relocs.emplace_back((PPCASM_RELOC)r.type, std::string(r.expr, r.expr_len), r.byte_offset, r.bit_offset, r.bit_count);
	}
	ctx->errorMsg.assign(out.error);
	ctx->alignmentRequirement = out.alignment;
	ctx->alignmentPaddingSize = out.padding;
	ctx->virtualAddressAligned = out.va_aligned;
	return ok;
}

static uint32 ppcAssembler_generateMaskRLW(int MB, int ME)
{
	uint32 maskMB = 0xFFFFFFFF >> MB;
	uint32 maskME = 0xFFFFFFFF << (31 - ME);
	uint32 mask = (MB <= ME) ? maskMB & maskME : maskMB | maskME;
	return mask;
}