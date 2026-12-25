// Cemu's own self-test of its assembler and disassembler (ppcAsmTest),
// which ran only in debug builds and never in the core; KAT_CHECK counts
// each check. Included by oracle_wrap.cpp, against the old code, and
// kat_c.cpp, against the C.
void _testAsm(uint32 expected, const char* iText)
{
	PPCAssemblerInOut ctx{};
	ctx.virtualAddress = 0;
	if (!ppcAssembler_assembleSingleInstruction(iText, &ctx))
	{
		KAT_CHECK(false);
		return;
	}
	KAT_CHECK(ctx.outputData.size() == 4);
	uint32 opcode = 0;
	opcode |= ((uint32)ctx.outputData[0] << 24);
	opcode |= ((uint32)ctx.outputData[1] << 16);
	opcode |= ((uint32)ctx.outputData[2] << 8);
	opcode |= ((uint32)ctx.outputData[3] << 0);
	KAT_CHECK(expected == opcode);

}

void _testAsmFail(const char* iText)
{
	PPCAssemblerInOut ctx{};
	ctx.virtualAddress = 0;
	if (!ppcAssembler_assembleSingleInstruction(iText, &ctx))
		return;
	KAT_CHECK(false); // should fail
}

void _testAsmArray(std::vector<uint8> expectedArray, const char* iText)
{
	PPCAssemblerInOut ctx{};
	ctx.virtualAddress = 0;
	if (!ppcAssembler_assembleSingleInstruction(iText, &ctx))
	{
		KAT_CHECK(false);
		return;
	}
	KAT_CHECK(ctx.outputData.size() == expectedArray.size());
	for (size_t offset = 0; offset < expectedArray.size(); offset++)
	{
		KAT_CHECK(ctx.outputData[offset] == expectedArray[offset]);
	}
}

void ppcAsmTestDisassembler()
{
	KAT_CHECK(_CanStoreInteger(5, 10, false));
	KAT_CHECK(_CanStoreInteger(1023, 10, false));
	KAT_CHECK(!_CanStoreInteger(1024, 10, false));
	KAT_CHECK(_CanStoreInteger(511, 10, true));
	KAT_CHECK(!_CanStoreInteger(512, 10, true));
	KAT_CHECK(_CanStoreInteger(-511, 10, true));
	KAT_CHECK(_CanStoreInteger(-512, 10, true));
	KAT_CHECK(!_CanStoreInteger(-513, 10, true));

	PPCDisassembledInstruction disasm;

	auto disassemble = [&](uint32 opcode, PPCASM_OP ppcAsmCode)
	{
		disasm = { 0 };
		ppcAssembler_disassemble(0x10000000, opcode, &disasm);
		KAT_CHECK(disasm.ppcAsmCode == ppcAsmCode);
	};

	auto checkOperandMask = [&](bool op0 = false, bool op1 = false, bool op2 = false, bool op3 = false)
	{
		bool hasOp0 = (disasm.operandMask & (1 << 0));
		bool hasOp1 = (disasm.operandMask & (1 << 1));
		bool hasOp2 = (disasm.operandMask & (1 << 2));
		bool hasOp3 = (disasm.operandMask & (1 << 3));

		KAT_CHECK(hasOp0 == op0);
		KAT_CHECK(hasOp1 == op1);
		KAT_CHECK(hasOp2 == op2);
		KAT_CHECK(hasOp3 == op3);
	};

	auto checkOpCR = [&](size_t index, uint8 crIndex)
	{
		KAT_CHECK(disasm.operand[index].type == PPCASM_OPERAND_TYPE_CR);
		KAT_CHECK(disasm.operand[index].registerIndex == crIndex);
	};

	auto checkOpCRBit = [&](size_t index, uint8 crIndex)
	{
		KAT_CHECK(disasm.operand[index].type == PPCASM_OPERAND_TYPE_CR_BIT);
		KAT_CHECK(disasm.operand[index].registerIndex == crIndex);
	};

	auto checkOpFPR = [&](size_t index, uint8 fprIndex)
	{
		KAT_CHECK(disasm.operand[index].type == PPCASM_OPERAND_TYPE_FPR);
		KAT_CHECK(disasm.operand[index].registerIndex == fprIndex);
	};

	auto checkOpGPR = [&](size_t index, uint8 gprIndex)
	{
		KAT_CHECK(disasm.operand[index].type == PPCASM_OPERAND_TYPE_GPR);
		KAT_CHECK(disasm.operand[index].registerIndex == gprIndex);
	};

	auto checkOpImm = [&](size_t index, sint32 imm)
	{
		KAT_CHECK(disasm.operand[index].type == PPCASM_OPERAND_TYPE_IMM);
		KAT_CHECK(disasm.operand[index].immS32 == imm);
	};

	auto checkOpBranchDst = [&](size_t index, sint32 relOffset)
	{
		KAT_CHECK(disasm.operand[index].type == PPCASM_OPERAND_TYPE_CIMM);
		KAT_CHECK(disasm.operand[index].immU32 == 0x10000000 + relOffset);
	};

	auto checkBranchHint = [&](bool isSet)
	{
		KAT_CHECK(disasm.branchHintBitSet == isSet);
	};

	// addi / subi
	_testAsm(0x3863FFFF, "addi r3, r3, -1");
	_testAsm(0x3863FFFF, "subi r3, r3, 1");
	_testAsm(0x387E0134, "addi r3, r30, 0x134");
	_testAsm(0x387E0134, "subi r3, r30, 0-0x134");
	disassemble(0x387E0134, PPCASM_OP_ADDI);
	checkOperandMask(true, true, true);
	checkOpGPR(0, 3);
	checkOpGPR(1, 30);
	checkOpImm(2, 0x134);

	// mulli
	_testAsm(0x1D1E0005, "mulli r8, r30, 5");
	disassemble(0x1D1E0005, PPCASM_OP_MULLI);
	checkOperandMask(true, true, true);
	checkOpGPR(0, 8);
	checkOpGPR(1, 30);
	checkOpImm(2, 5);

	// mulli
	_testAsm(0x1CFEFFF8, "mulli r7, r30, 0-(2 + 2 + 2 + 2)"); // -8
	disassemble(0x1CFEFFF8, PPCASM_OP_MULLI);
	checkOperandMask(true, true, true);
	checkOpGPR(0, 7);
	checkOpGPR(1, 30);
	checkOpImm(2, -8);

	// subfic
	_testAsm(0x2304002F, "subfic r24, r4, 0x2F");
	disassemble(0x2304002F, PPCASM_OP_SUBFIC);
	checkOperandMask(true, true, true);
	checkOpGPR(0, 24);
	checkOpGPR(1, 4);
	checkOpImm(2, 0x2F);

	// fcmpu cr7, f1, f0
	_testAsm(0xFF810000, "fcmpu cr7, f1, f0");
	disassemble(0xFF810000, PPCASM_OP_FCMPU);
	checkOperandMask(true, true, true);
	checkOpCR(0, 7);
	checkOpFPR(1, 1);
	checkOpFPR(2, 0);

	// fcmpu cr0, f1, f0
	_testAsm(0xFC010000, "fcmpu cr0, f1, f0");
	disassemble(0xFC010000, PPCASM_OP_FCMPU);
	checkOperandMask(true, true, true);
	checkOpCR(0, 0);
	checkOpFPR(1, 1);
	checkOpFPR(2, 0);

	// cmpwi r9, -1
	_testAsm(0x2C09FFFF, "cmpwi r9, -1");
	disassemble(0x2C09FFFF, PPCASM_OP_CMPWI);
	checkOperandMask(false, true, true);
	checkOpGPR(1, 9);
	checkOpImm(2, -1);
	// cmpwi cr7, r9, 0
	_testAsm(0x2F890000, "cmpwi cr7, r9, 0");
	disassemble(0x2F890000, PPCASM_OP_CMPWI);
	checkOperandMask(true, true, true);
	checkOpCR(0, 7);
	checkOpGPR(1, 9);
	checkOpImm(2, 0);
	// cmplwi r3, 0xF
	_testAsm(0x2803000F, "cmplwi r3, 0xF");
	disassemble(0x2803000F, PPCASM_OP_CMPLWI);
	checkOperandMask(false, true, true);
	checkOpGPR(1, 3);
	checkOpImm(2, 0xF);
	// cmpw cr7, r4, r10
	_testAsm(0x7F845000, "cmpw cr7, r4, r10");
	disassemble(0x7F845000, PPCASM_OP_CMPW);
	checkOperandMask(true, true, true);
	checkOpCR(0, 7);
	checkOpGPR(1, 4);
	checkOpGPR(2, 10);
	// cmplw cr7, r31, r9
	_testAsm(0x7F9F4840, "cmplw cr7, r31, r9");
	disassemble(0x7F9F4840, PPCASM_OP_CMPLW);
	checkOperandMask(true, true, true);
	checkOpCR(0, 7);
	checkOpGPR(1, 31);
	checkOpGPR(2, 9);
	// cmplw r24, r28
	_testAsm(0x7C18E040, "cmplw r24, r28");
	disassemble(0x7C18E040, PPCASM_OP_CMPLW);
	checkOperandMask(false, true, true);
	checkOpGPR(1, 24);
	checkOpGPR(2, 28);

	// b .+0x18
	_testAsm(0x48000018, "b .+0x18");
	// b 0x10000018
	//_testAsm(0x48000018, "b 0x10000018");

	// bgt cr7, .+0x40
	_testAsm(0x419D0040, "bgt cr7, .+0x40");
	disassemble(0x419D0040, PPCASM_OP_BGT);
	checkOperandMask(true, true);
	checkOpCR(0, 7);
	checkOpBranchDst(1, 0x40);
	checkBranchHint(false);
	// bnl cr7, .+0x40 (alias to bgt)
	_testAsm(0x419D0040, "bnl cr7, .+0x40");
	// beq cr7, .+0x14
	_testAsm(0x419E0014, "beq cr7, .+0x14");
	disassemble(0x419E0014, PPCASM_OP_BEQ);
	checkOperandMask(true, true);
	checkOpCR(0, 7);
	checkOpBranchDst(1, 0x14);
	checkBranchHint(false);
	// beq .-0x4C
	_testAsm(0x4182FFB4, "beq .-0x4C");
	disassemble(0x4182FFB4, PPCASM_OP_BEQ);
	checkOperandMask(true);
	checkOpBranchDst(0, -0x4C);
	checkBranchHint(false);
	// beq+ .+8
	_testAsm(0x41A20008, "beq+ .+8");
	disassemble(0x41A20008, PPCASM_OP_BEQ);
	checkOperandMask(true, false);
	checkOpBranchDst(0, +0x8);
	checkBranchHint(true);

	// cror
	_testAsm(0x4F5DF382, "cror 4*cr6+eq, 4*cr7+gt, 4*cr7+eq");
	_testAsm(0x4C411B82, "cror eq, gt, so");
	disassemble(0x4F5DF382, PPCASM_OP_CROR);
	checkOperandMask(true, true, true);
	checkOpCRBit(0, 6 * 4 + 2);
	checkOpCRBit(1, 7 * 4 + 1);
	checkOpCRBit(2, 7 * 4 + 2);

	// slw & srw
	_testAsm(0x7D202030, "slw r0, r9, r4");
	_testAsm(0x7D80FC31, "srw. r0, r12, r31");
	disassemble(0x7D202030, PPCASM_OP_SLW);
	checkOperandMask(true, true, true);
	checkOpGPR(0, 0);
	checkOpGPR(1, 9);
	checkOpGPR(2, 4);

	// FADD
	_testAsm(0xFC29502A, "fadd f1, f9, f10");
	disassemble(0xFC29502A, PPCASM_OP_FADD);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 1);
	checkOpFPR(1, 9);
	checkOpFPR(2, 10);

	// FSUB
	_testAsm(0xFDAB4028, "fsub f13, f11, f8");
	_testAsm(0xFD0D4828, "fsub f8, f13, f9");
	disassemble(0xFD0D4828, PPCASM_OP_FSUB);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 8);
	checkOpFPR(1, 13);
	checkOpFPR(2, 9);

	// FMUL
	_testAsm(0xFD4B0332, "fmul f10, f11, f12");
	disassemble(0xFD4B0332, PPCASM_OP_FMUL);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 10);
	checkOpFPR(1, 11);
	checkOpFPR(2, 12);

	// FDIV
	_testAsm(0xFD885824, "fdiv f12, f8, f11");
	disassemble(0xFD885824, PPCASM_OP_FDIV);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 12);
	checkOpFPR(1, 8);
	checkOpFPR(2, 11);

	// FMADD
	_testAsm(0xFC2A0A3A, "fmadd f1, f10, f8, f1");
	_testAsm(0xFC0A0B7A, "fmadd f0, f10, f13, f1");
	_testAsm(0xFFE0F33A, "fmadd f31, f0, f12, f30");
	disassemble(0xFFE0F33A, PPCASM_OP_FMADD);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 31);
	checkOpFPR(1, 0);
	checkOpFPR(2, 12);
	checkOpFPR(3, 30);

	// FNMADDS
	_testAsm(0xED8A627E, "fnmadds f12, f10, f9, f12");
	disassemble(0xED8A627E, PPCASM_OP_FNMADDS);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 12);
	checkOpFPR(1, 10);
	checkOpFPR(2, 9);
	checkOpFPR(3, 12);

	// still missing test cases: FNMADD, FMADDS

	// FMSUB
	_testAsm(0xFC1C0338, "fmsub f0, f28, f12, f0");
	_testAsm(0xFD204B38, "fmsub f9, f0, f12, f9");
	disassemble(0xFD204B38, PPCASM_OP_FMSUB);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 9);
	checkOpFPR(1, 0);
	checkOpFPR(2, 12);
	checkOpFPR(3, 9);

	// FNMSUB
	_testAsm(0xFD7DCB3C, "fnmsub f11, f29, f12, f25");
	disassemble(0xFD7DCB3C, PPCASM_OP_FNMSUB);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 11);
	checkOpFPR(1, 29);
	checkOpFPR(2, 12);
	checkOpFPR(3, 25);

	// FMSUBS
	_testAsm(0xEE3D5838, "fmsubs f17, f29, f0, f11");
	_testAsm(0xEDB84AB8, "fmsubs f13, f24, f10, f9");
	disassemble(0xEDB84AB8, PPCASM_OP_FMSUBS);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 13);
	checkOpFPR(1, 24);
	checkOpFPR(2, 10);
	checkOpFPR(3, 9);

	// FNMSUBS
	_testAsm(0xED4951BC, "fnmsubs f10, f9, f6, f10");
	_testAsm(0xED253AFC, "fnmsubs f9, f5, f11, f7");
	disassemble(0xED253AFC, PPCASM_OP_FNMSUBS);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 9);
	checkOpFPR(1, 5);
	checkOpFPR(2, 11);
	checkOpFPR(3, 7);

	// FRSQRTE
	_testAsm(0xFCE06034, "frsqrte f7, f12");
	_testAsm(0xFCC06834, "frsqrte f6, f13");
	disassemble(0xFCC06834, PPCASM_OP_FRSQRTE);
	checkOperandMask(true, true);
	checkOpFPR(0, 6);
	checkOpFPR(1, 13);

	// FRSP
	_testAsm(0xFFA03018, "frsp f29, f6");
	disassemble(0xFFA03018, PPCASM_OP_FRSP);
	checkOperandMask(true, true);
	checkOpFPR(0, 29);
	checkOpFPR(1, 6);

	// FNEG
	_testAsm(0xFDA05850, "fneg f13, f11");
	disassemble(0xFDA05850, PPCASM_OP_FNEG);
	checkOperandMask(true, true);
	checkOpFPR(0, 13);
	checkOpFPR(1, 11);

	// FMR
	_testAsm(0xFCE06090, "fmr f7, f12");
	disassemble(0xFCE06090, PPCASM_OP_FMR);
	checkOperandMask(true, true);
	checkOpFPR(0, 7);
	checkOpFPR(1, 12);

	// FABS
	_testAsm(0xFC200A10, "fabs f1, f1");
	disassemble(0xFC200A10, PPCASM_OP_FABS);
	checkOperandMask(true, true);
	checkOpFPR(0, 1);
	checkOpFPR(1, 1);

	// FCTIWZ
	_testAsm(0xFD80401E, "fctiwz f12, f8");
	disassemble(0xFD80401E, PPCASM_OP_FCTIWZ);
	checkOperandMask(true, true);
	checkOpFPR(0, 12);
	checkOpFPR(1, 8);

	// PS_MADD
	_testAsm(0x1168637A, "ps_madd   f11, f8, f13, f12");
	disassemble(0x1168637A, PPCASM_OP_PS_MADD);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 11);
	checkOpFPR(1, 8);
	checkOpFPR(2, 13);
	checkOpFPR(3, 12);

	// PS_MSUB
	_testAsm(0x11A55FF8, "ps_msub f13, f5, f31, f11");
	disassemble(0x11A55FF8, PPCASM_OP_PS_MSUB);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 13);
	checkOpFPR(1, 5);
	checkOpFPR(2, 31);
	checkOpFPR(3, 11);

	// PS_NMADD
	_testAsm(0x118850FE, "ps_nmadd f12, f8, f3, f10");
	disassemble(0x118850FE, PPCASM_OP_PS_NMADD);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 12);
	checkOpFPR(1, 8);
	checkOpFPR(2, 3);
	checkOpFPR(3, 10);

	// PS_NMSUB
	_testAsm(0x112832FC, "ps_nmsub f9, f8, f11, f6");
	disassemble(0x112832FC, PPCASM_OP_PS_NMSUB);
	checkOperandMask(true, true, true, true);
	checkOpFPR(0, 9);
	checkOpFPR(1, 8);
	checkOpFPR(2, 11);
	checkOpFPR(3, 6);

	// PS_ADD
	_testAsm(0x112A582A, "ps_add f9, f10, f11");
	disassemble(0x112A582A, PPCASM_OP_PS_ADD);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 9);
	checkOpFPR(1, 10);
	checkOpFPR(2, 11);

	// PS_SUB
	_testAsm(0x11663828, "ps_sub f11, f6, f7");
	disassemble(0x11663828, PPCASM_OP_PS_SUB);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 11);
	checkOpFPR(1, 6);
	checkOpFPR(2, 7);

	// PS_MUL
	_testAsm(0x11680332, "ps_mul f11, f8, f12");
	disassemble(0x11680332, PPCASM_OP_PS_MUL);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 11);
	checkOpFPR(1, 8);
	checkOpFPR(2, 12);

	// PS_DIV
	_testAsm(0x10A45824, "ps_div f5, f4, f11");
	disassemble(0x10A45824, PPCASM_OP_PS_DIV);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 5);
	checkOpFPR(1, 4);
	checkOpFPR(2, 11);

	// PS_MERGE10
	_testAsm(0x10CC6C20, "ps_merge00 f6, f12, f13");
	disassemble(0x10CC6C20, PPCASM_OP_PS_MERGE00);
	checkOperandMask(true, true, true);
	checkOpFPR(0, 6);
	checkOpFPR(1, 12);
	checkOpFPR(2, 13);

	// LWBRX
	_testAsm(0x7C642C2C, "lwbrx r3, r4, r5");
	_testAsm(0x7C604C2C, "lwbrx r3, 0, r9"); // rA = 0 form
	disassemble(0x7C642C2C, PPCASM_OP_LWBRX);
	checkOperandMask(true, true, true);
	checkOpGPR(0, 3);
	checkOpGPR(1, 4);
	checkOpGPR(2, 5);

	// LHBRX
	_testAsm(0x7C642E2C, "lhbrx r3, r4, r5");
	_testAsm(0x7C604E2C, "lhbrx r3, 0, r9"); // rA = 0 form
	disassemble(0x7C642E2C, PPCASM_OP_LHBRX);
	checkOperandMask(true, true, true);
	checkOpGPR(0, 3);
	checkOpGPR(1, 4);
	checkOpGPR(2, 5);

	// BDZLR (no operands)
	_testAsm(0x4E400020, "bdzlr");
	disassemble(0x4E400020, PPCASM_OP_BDZLR);
	checkOperandMask(false, false, false);

	// BDNZLR (no operands)
	_testAsm(0x4E000020, "bdnzlr");
	disassemble(0x4E000020, PPCASM_OP_BDNZLR);
	checkOperandMask(false, false, false);

	// BLR / BLRL. The LK bit must not be ignored, otherwise these two alias each other
	_testAsm(0x4E800020, "blr");
	disassemble(0x4E800020, PPCASM_OP_BLR);
	checkOperandMask(false, false, false);
	_testAsm(0x4E800021, "blrl");
	disassemble(0x4E800021, PPCASM_OP_BLRL);
	checkOperandMask(false, false, false);

	// BDZLRL / BDNZLRL (same as BDZLR/BDNZLR but with LK set)
	_testAsm(0x4E400021, "bdzlrl");
	disassemble(0x4E400021, PPCASM_OP_BDZLRL);
	checkOperandMask(false, false, false);
	_testAsm(0x4E000021, "bdnzlrl");
	disassemble(0x4E000021, PPCASM_OP_BDNZLRL);
	checkOperandMask(false, false, false);

	// random extra tests
	_testAsm(0x419D0040, "bgt cr7, .+0x40");
	_testAsm(0x50AB042E, "rlwimi r11, r5, 0,16,23");
	_testAsm(0xFF810000, "fcmpu cr7, f1, f0");
	_testAsm(0xFC010000, "fcmpu cr0, f1, f0");
	_testAsm(0x7F845000, "cmpw cr7, r4, r10");
	_testAsm(0x2C090000, "cmpwi r9, 0"); // implicit cr0
	_testAsm(0x2C090000, "cmpwi cr0, r9, 0");
	_testAsm(0x2F9E001F, "cmpwi cr7, r30, 0x1F");
	_testAsm(0x7D573850, "subf r10, r23, r7");
	_testAsm(0x7D573850, "sub r10, r7, r23"); // alias for subf
	_testAsm(0x7D862851, "subf. r12, r6, r5");
	_testAsm(0x7D7C1896, "mulhw r11, r28, r3");
	_testAsm(0x7D436016, "mulhwu r10, r3, r12");
	_testAsm(0x7FE318F8, "nor r3, r31, r3");
	_testAsm(0x7D29F8F8, "nor r9, r9, r31");
	_testAsm(0x7F26C8F8, "nor r6, r25, r25");
	_testAsm(0x7F26C8F8, "not r6, r25"); // alias for nor where rA == rB
	_testAsm(0x7FE4FB78, "mr r4, r31"); // alias for or where rA == rB
	_testAsm(0x7C7EEAA6, "mfspr r3, spr958");
	_testAsm(0x7C78E3A6, "mtspr spr920, r3");
	_testAsm(0x7D6802A6, "mflr r11");
	_testAsm(0x7E6902A6, "mfctr r19");
	_testAsm(0x7D430034, "cntlzw r3, r10");
	_testAsm(0x7C640774, "extsb r4, r3");
	_testAsm(0x1C8A00B8, "mulli r4, r10, 0xB8");
	_testAsm(0x1CFEFFF8, "mulli r7, r30, -8");
	_testAsm(0x1CFE8000, "mulli r7, r30, -0x8000");
	_testAsm(0x1CFE7FFF, "mulli r7, r30, 0x7FFF");
	_testAsmFail("mulli r7, r30, -0x8001");
	_testAsmFail("mulli r7, r30, 0x8000");
	_testAsm(0x38E0FFFF, "li r7, 0xFFFF"); // li/lis allows both signed and unsigned 16-bit range
	_testAsm(0x38E0FFFF, "li r7, -1");
	_testAsm(0x38E08000, "li r7, -0x8000");
	_testAsmFail("li r7, -0x8001");
	_testAsmFail("li r7, 0xFFFF+1");

	// test set 2
	_testAsm(0x7c0903a6, "mtctr     r0");
	_testAsm(0x7c6903a6, "mtctr     r3");
	_testAsm(0x7d0903a6, "mtctr     r8");
	_testAsm(0x7d2903a6, "mtctr     r9");
	_testAsm(0x7c0803a6, "mtlr      r0");
	_testAsm(0x7c6803a6, "mtlr      r3");
	_testAsm(0x7c8803a6, "mtlr      r4");
	_testAsm(0x7c065896, "mulhw     r0, r6, r11");
	_testAsm(0x7ce85096, "mulhw     r7, r8, r10");
	_testAsm(0x7d494096, "mulhw     r10, r9, r8");
	_testAsm(0x7ca4c016, "mulhwu    r5, r4, r24");
	_testAsm(0x7ce53016, "mulhwu    r7, r5, r6");
	_testAsm(0x7d373816, "mulhwu    r9, r23, r7");
	_testAsm(0x7d664816, "mulhwu    r11, r6, r9");
	_testAsm(0x1d2ae09e, "mulli     r9, r10, -0x1F62");
	_testAsm(0x1fe900ff, "mulli     r31, r9, 0xFF");
	_testAsm(0x1ffefffe, "mulli     r31, r30, -2");
	_testAsm(0x7e4531d6, "mullw     r18, r5, r6");
	_testAsm(0x7fe429d6, "mullw     r31, r4, r5");
	_testAsm(0x7d0951d7, "mullw.    r8, r9, r10");
	_testAsm(0x7f0941d7, "mullw.    r24, r9, r8");
	_testAsm(0x7c6600d0, "neg       r3, r6");
	_testAsm(0x7df600d0, "neg       r15, r22");
	_testAsm(0x7eeb00d0, "neg       r23, r11");
	_testAsm(0x7ca428f8, "not       r4, r5");
	_testAsm(0x7df578f8, "not       r21, r15");
	_testAsm(0x7fe9f8f8, "not       r9, r31");
	_testAsm(0x7fc83378, "or        r8, r30, r6");
	_testAsm(0x7de6a379, "or.       r6, r15, r20");
	_testAsm(0x7f29fb79, "or.       r9, r25, r31");
	_testAsm(0x7ceafb38, "orc       r10, r7, r31");
	_testAsm(0x7fbe4338, "orc       r30, r29, r8");
	_testAsm(0x63a90001, "ori       r9, r29, 1");
	_testAsm(0x63c3b46e, "ori       r3, r30, 0xB46E");
	_testAsm(0x63e4ffff, "ori       r4, r31, 0xFFFF");
	_testAsm(0x650a8000, "oris      r10, r8, 0x8000");
	_testAsm(0x676c792e, "oris      r12, r27, 0x792E");
	_testAsm(0x6788ffff, "oris      r8, r28, 0xFFFF");
	_testAsm(0x67ea3fe0, "oris      r10, r31, 0x3FE0");
	_testAsm(0x51231fb8, "rlwimi    r3, r9, 3,30,28");
	_testAsm(0x5249fefe, "rlwimi    r9, r18, 31,27,31");
	_testAsm(0x52513a20, "rlwimi    r17, r18, 7,8,16");
	_testAsm(0x53494420, "rlwimi    r9, r26, 8,16,16");
	_testAsm(0x53657269, "rlwimi.   r5, r27, 14,9,20");
	_testAsm(0x546906f2, "rlwinm    r9, r3, 0,27,25");
	_testAsm(0x55284ad6, "rlwinm    r8, r9, 9,11,11");
	_testAsm(0x57c90428, "rlwinm    r9, r30, 0,16,20");
	_testAsm(0x57e5d57a, "rlwinm    r5, r31, 26,21,29");
	_testAsm(0x57ea34b0, "rlwinm    r10, r31, 6,18,24");
	_testAsm(0x54e1bbb1, "rlwinm.   r1, r7, 23,14,24");
	_testAsm(0x550707fb, "rlwinm.   r7, r8, 0,31,29");
	_testAsm(0x552003f1, "rlwinm.   r0, r9, 0,15,24");
	_testAsm(0x5527022f, "rlwinm.   r7, r9, 0,8,23");
	_testAsm(0x55270777, "rlwinm.   r7, r9, 0,29,27");
	_testAsm(0x552a0777, "rlwinm.   r10, r9, 0,29,27");
	_testAsm(0x552a07b9, "rlwinm.   r10, r9, 0,30,28");
	_testAsm(0x5d5f583e, "rotlw     r31, r10, r11");
	_testAsm(0x5eea703e, "rotlw     r10, r23, r14");
	_testAsm(0x5f0ab03e, "rotlw     r10, r24, r22");
	_testAsm(0x541a783e, "rotlwi    r26, r0, 15");
	_testAsm(0x5488383e, "rotlwi    r8, r4, 7");
	_testAsm(0x5779683e, "rotlwi    r25, r27, 13");
	_testAsm(0x54e4c83e, "rotrwi    r4, r7, 7");
	_testAsm(0x7eeaf830, "slw       r10, r23, r31");
	_testAsm(0x7f68c030, "slw       r8, r27, r24");
	_testAsm(0x7fe8f030, "slw       r8, r31, r30");
	_testAsm(0x7f484831, "slw.      r8, r26, r9");
	_testAsm(0x7f844031, "slw.      r4, r28, r8");
	_testAsm(0x57e42036, "slwi      r4, r31, 4");
	_testAsm(0x57e42834, "slwi      r4, r31, 5");
	_testAsm(0x57f37820, "slwi      r19, r31, 15");
	_testAsm(0x5488083d, "slwi.     r8, r4, 1");
	_testAsm(0x552a3033, "slwi.     r10, r9, 6");
	_testAsm(0x5647083d, "slwi.     r7, r18, 1");
	_testAsm(0x7c879e30, "sraw      r7, r4, r19");
	_testAsm(0x7c891e30, "sraw      r9, r4, r3");
	_testAsm(0x7fca4e30, "sraw      r10, r30, r9");
	_testAsm(0x7d380e70, "srawi     r24, r9, 1");
	_testAsm(0x7c79fe71, "srawi.    r25, r3, 0x1F");
	_testAsm(0x7fb91e71, "srawi.    r25, r29, 3");
	_testAsm(0x7cc33c30, "srw       r3, r6, r7");
	_testAsm(0x7d09e430, "srw       r9, r8, r28");
	_testAsm(0x7d3d4430, "srw       r29, r9, r8");
	_testAsm(0x5403d97e, "srwi      r3, r0, 5");
	_testAsm(0x57dc843e, "srwi      r28, r30, 16");
	_testAsm(0x552a463f, "srwi.     r10, r9, 24");
	_testAsm(0x5532c9ff, "srwi.     r18, r9, 7");
	_testAsm(0x57f8f87f, "srwi.     r24, r31, 1");
	_testAsm(0x9be80201, "stb       r31, 0x201(r8)");
	_testAsm(0x9bfafffc, "stb       r31, -4(r26)");
	_testAsm(0x9bfeffff, "stb       r31, -1(r30)");
	_testAsm(0x9dc3ffff, "stbu      r14, -1(r3)");
	_testAsm(0x9e55006f, "stbu      r18, 0x6F(r21)");
	_testAsm(0x9fdc2008, "stbu      r30, 0x2008(r28)");
	_testAsm(0x7ce521ee, "stbux     r7, r5, r4");
	_testAsm(0x7d4919ee, "stbux     r10, r9, r3");
	_testAsm(0x7f6919ee, "stbux     r27, r9, r3");
	_testAsm(0x7c0531ae, "stbx      r0, r5, r6");
	_testAsm(0x7d4941ae, "stbx      r10, r9, r8");
	_testAsm(0x7fdfe9ae, "stbx      r30, r31, r29");
	_testAsm(0xdb690038, "stfd      f27, 0x38(r9)");
	_testAsm(0xdb890040, "stfd      f28, 0x40(r9)");
	_testAsm(0xde230008, "stfdu     f17, 8(r3)");
	_testAsm(0x7c1235ae, "stfdx     f0, r18, r6");
	_testAsm(0x7c1f3dae, "stfdx     f0, r31, r7");
	_testAsm(0x7c1f45ae, "stfdx     f0, r31, r8");
	_testAsm(0x7c001fae, "stfiwx    f0, 0, r3");
	_testAsm(0x7c3e4fae, "stfiwx    f1, r30, r9");
	_testAsm(0x7fa04fae, "stfiwx    f29, 0, r9");
	_testAsm(0xd008fffc, "stfs      f0, -4(r8)");
	_testAsm(0xd3ff1604, "stfs      f31, 0x1604(r31)");
	_testAsm(0xd41e001c, "stfsu     f0, 0x1C(r30)");
	_testAsm(0x7d87356e, "stfsux    f12, r7, r6");
	_testAsm(0x7c104d2e, "stfsx     f0, r16, r9");
	_testAsm(0x7f5d452e, "stfsx     f26, r29, r8");
	_testAsm(0xb3bf000e, "sth       r29, 0xE(r31)");
	_testAsm(0xb3f8fffc, "sth       r31, -4(r24)");
	_testAsm(0xb3fa0000, "sth       r31, 0(r26)");
	_testAsm(0xb3fd0000, "sth       r31, 0(r29)");
	_testAsm(0xb528105a, "sthu      r9, 0x105A(r8)");
	_testAsm(0xb52afffe, "sthu      r9, -2(r10)");
	_testAsm(0xb53f0002, "sthu      r9, 2(r31)");
	_testAsm(0x7c69536e, "sthux     r3, r9, r10");
	_testAsm(0x7c8a3b6e, "sthux     r4, r10, r7");
	_testAsm(0x7c0ca32e, "sthx      r0, r12, r20");
	_testAsm(0x7d242b2e, "sthx      r9, r4, r5");
	_testAsm(0x7fe93b2e, "sthx      r31, r9, r7");
	_testAsm(0xbdd0b4d0, "stmw      r14, -0x4B30(r16)");
	_testAsm(0xbed182d1, "stmw      r22, -0x7D2F(r17)");
	_testAsm(0x7cbb65aa, "stswi     r5, r27, 0xC");
	_testAsm(0x7cbe05aa, "stswi     r5, r30, 0");
	_testAsm(0x91348378, "stw       r9, -0x7C88(r20)");
	_testAsm(0x93e9fddc, "stw       r31, -0x224(r9)");
	_testAsm(0x93fe45c8, "stw       r31, 0x45C8(r30)");
	_testAsm(0x7c604d2c, "stwbrx    r3, 0, r9");
	_testAsm(0x7d20f52c, "stwbrx    r9, 0, r30");
	_testAsm(0x7fa04d2c, "stwbrx    r29, 0, r9");
	_testAsm(0x7d20512d, "stwcx.    r9, 0, r10");
	_testAsm(0x94650208, "stwu      r3, 0x208(r5)");
	_testAsm(0x953ffffc, "stwu      r9, -4(r31)");
	_testAsm(0x97fe0208, "stwu      r31, 0x208(r30)");
	_testAsm(0x7d21196e, "stwux     r9, r1, r3");
	_testAsm(0x7d23516e, "stwux     r9, r3, r10");
	_testAsm(0x7d41496e, "stwux     r10, r1, r9");
	_testAsm(0x7cbc512e, "stwx      r5, r28, r10");
	_testAsm(0x7d5ce92e, "stwx      r10, r28, r29");
	_testAsm(0x7ffee92e, "stwx      r31, r30, r29");
	_testAsm(0x7c1ec050, "subf      r0, r30, r24");
	_testAsm(0x7fbee050, "subf      r29, r30, r28");
	_testAsm(0x7fe91850, "subf      r31, r9, r3");
	_testAsm(0x7c1e5851, "subf.     r0, r30, r11");
	_testAsm(0x7fc42851, "subf.     r30, r4, r5");
	_testAsm(0x7fc74851, "subf.     r30, r7, r9");
	_testAsm(0x7cffd810, "subfc     r7, r31, r27");
	_testAsm(0x7d053010, "subfc     r8, r5, r6");
	_testAsm(0x7d093810, "subfc     r8, r9, r7");
	_testAsm(0x7f884910, "subfe     r28, r8, r9");
	_testAsm(0x7fe95110, "subfe     r31, r9, r10");
	_testAsm(0x7fea4910, "subfe     r31, r10, r9");
	_testAsm(0x20d0b2d1, "subfic    r6, r16, -0x4D2F");
	_testAsm(0x2109fc02, "subfic    r8, r9, -0x3FE");
	_testAsm(0x2144001f, "subfic    r10, r4, 0x1F");
	_testAsm(0x7c04f278, "xor       r4, r0, r30");
	_testAsm(0x7c08fa78, "xor       r8, r0, r31");
	_testAsm(0x7c0b4a78, "xor       r11, r0, r9");
	_testAsm(0x68640008, "xori      r4, r3, 8");
	_testAsm(0x68652064, "xori      r5, r3, 0x2064");
	_testAsm(0x692076c3, "xori      r0, r9, 0x76C3");
	_testAsm(0x6c0a8000, "xoris     r10, r0, 0x8000");
	_testAsm(0x6c68ffff, "xoris     r8, r3, 0xFFFF");
	_testAsm(0x6c617267, "xoris     r1, r3, 0x7267");
	_testAsm(0x6fe98000, "xoris     r9, r31, 0x8000");
	_testAsm(0x6fe9f000, "xoris     r9, r31, 0xF000");
	_testAsm(0x6fe9ff00, "xoris     r9, r31, 0xFF00");
	_testAsm(0x6fe9ffff, "xoris     r9, r31, 0xFFFF");

	// mfcr / mtcrf
	_testAsm(0x7D800026, "mfcr r12");
	disassemble(0x7D800026, PPCASM_OP_MFCR);
	checkOperandMask(true);
	checkOpGPR(0, 12);

	_testAsm(0x7D808120, "mtcrf 8, r12");
	disassemble(0x7D808120, PPCASM_OP_MTCRF);
	checkOperandMask(true, true);
	checkOpImm(0, 8);
	checkOpGPR(1, 12);

	_testAsm(0x4E1C0000, "mcrf cr4, cr7");
	disassemble(0x4E1C0000, PPCASM_OP_MCRF);
	checkOperandMask(true, true);
	checkOpCR(0, 4);
	checkOpCR(1, 7);

	// data directives
	_testAsmArray({ 0x00, 0x00, 0x00, 0x01 }, ".int 1");
	_testAsmArray({ 0x00, 0x00, 0x00, 0x01, 0x11, 0x22, 0x33, 0x44 }, ".int 1, 0x11223344");
	_testAsmArray({ 0x42, 0xf6, 0x00, 0x00 }, ".float 123.0");
	_testAsmArray({ 0x7f }, ".byte 0x7f");
	_testAsmArray({ 0x74, 0x65, 0x73, 0x74, 0x00 }, ".byte \"test\"");
	_testAsmArray({ 0x41, 0x42, 0x43, 0x00, 0x74, 0x65, 0x73, 0x74, 0x00 }, ".byte \"ABC\", \"test\"");
	_testAsmArray({ 0x68, 0x65, 0x6c, 0x6c, 0x6f, 0x22, 0x77, 0x6f, 0x72, 0x6c, 0x64, 0x00, 0x00 }, R"(.byte "hello\"world", 0)");
	_testAsmArray({ 0x61, 0x5c, 0x00, 0x00 }, R"(.byte "a\\", 0)");
	_testAsmArray({ 0x61, 0x5c, 0x22, 0x62, 0x00, 0x00 }, R"(.byte "a\\\"b", 0)");

}
