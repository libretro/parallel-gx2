// The PPC assembler and disassembler in C (src/Cemu/PPCAssembler/ppc_asm.c)
// against Cemu's C++ as it was (oracle_asm.cpp): the old self-test run on
// both, every name, random lines of every mnemonic and directive with
// operands good and bad compared output, relocations, alignment and error
// alike, and random opcodes disassembled.
#include <cstdio>
#include <cstring>
#include <string>

#include "asm_result.h"

static int failures;
static unsigned long compared, assembled, threw;

static uint32_t rng_state = 0x9E3779B9u;
static uint32_t rnd()
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state;
}

template<size_t N>
static const char* pick(const char* const (&list)[N])
{
	return list[rnd() % N];
}

static const char* const mnemonics[] = {
	"addi", "subi", "addis", "addic", "addic.", "add", "add.", "subf", "subf.", "subfc", "subfc.",
	"subfe", "subfe.", "subfic", "sub", "sub.", "mulli", "mullw", "mullw.", "mulhw", "mulhw.",
	"mulhwu", "mulhwu.", "divw", "divw.", "divwu", "divwu.", "and", "and.", "andc", "andc.", "or",
	"or.", "orc", "xor", "nor", "nor.", "not", "not.", "neg", "neg.", "andi.", "andis.", "ori",
	"oris", "xori", "xoris", "cntlzw", "extsb", "extsh", "cntlzw.", "extsb.", "extsh.", "sraw",
	"sraw.", "srawi", "srawi.", "slw", "slw.", "srw", "srw.", "rlwinm", "rlwinm.", "rlwimi",
	"rlwimi.", "extlwi", "extlwi.", "extrwi", "extrwi.", "rotlwi", "rotlwi.", "rotrwi", "rotrwi.",
	"slwi", "slwi.", "srwi", "srwi.", "clrlwi", "clrlwi.", "clrrwi", "clrrwi.", "rlwnm", "rlwnm.",
	"rotlw", "rotlw.", "cmpwi", "cmplwi", "cmpw", "cmplw", "mr", "mr.", "mfspr", "mtspr", "lmw",
	"lwz", "lwzu", "lwzx", "lwzux", "lhz", "lhzu", "lhzx", "lhzux", "lha", "lhau", "lhax", "lhaux",
	"lbz", "lbzu", "lbzx", "lbzux", "stmw", "stw", "stwu", "stwx", "stwux", "sth", "sthu", "sthx",
	"sthux", "stb", "stbu", "stbx", "stbux", "lwbrx", "lhbrx", "stwbrx", "sthbrx", "stswi", "lwarx",
	"stwcx.", "b", "ba", "bl", "bla", "bc", "bne", "beq", "bge", "bgt", "blt", "ble", "bdz", "bdnz",
	"bnl", "bng", "blr", "blrl", "bltlr", "blelr", "beqlr", "bgelr", "bgtlr", "bnelr", "bdzlr",
	"bdnzlr", "bdzlrl", "bdnzlrl", "bctr", "bctrl", "cror", "crorc", "crxor", "creqv", "crnor",
	"crand", "crnand", "crandc", "crset", "crclr", "lfs", "lfsu", "lfsx", "lfsux", "lfd", "lfdu",
	"lfdx", "lfdux", "stfs", "stfsu", "stfsx", "stfsux", "stfd", "stfdu", "stfdx", "stfdux",
	"stfiwx", "fmr", "fabs", "fneg", "frsp", "frsqrte", "fadd", "fadds", "fsub", "fsubs", "fmul",
	"fmuls", "fdiv", "fdivs", "fmadd", "fmadds", "fnmadd", "fnmadds", "fmsub", "fmsubs", "fnmsub",
	"fnmsubs", "fctiwz", "fcmpu", "fcmpo", "ps_merge00", "ps_merge01", "ps_merge10", "ps_merge11",
	"ps_add", "ps_sub", "ps_div", "ps_mul", "ps_madd", "ps_msub", "ps_nmadd", "ps_nmsub", "isync",
	"mfcr", "mtcrf", "mcrf", "nop", "li", "lis", "mflr", "mtlr", "mfctr", "mtctr", "ukn", "undef",
	"frobnicate", ".float", ".double", ".int", ".uint", ".ptr", ".u32", ".long", ".word", ".u16",
	".short", ".byte", ".string", ".u8", ".char", ".align", ".ALIGN", "ADDI", "Lwz",
	"averyveryveryverylongmnemonicname", "averyveryveryverylongmnemonicnam"};

static const char* const registers[] = {
	"r0", "r1", "r3", "r31", "r32", "R5", "r-0", "r-1", "r+1", "r", "r03", "r 3", " r4 ", "rx", "r99999999999",
	"f0", "f12", "f31", "f32", "F7", "f", "cr0", "cr1", "cr7", "cr8", "CR3", "cr", "cr-0",
	"spr8", "spr9", "spr1023", "spr1024", "SPR272", "0", "1", "lr"};

static const char* const numbers[] = {
	"0", "1", "-1", "5", "31", "32", "-32", "15", "16", "255", "256", "0x7FFF", "0x8000", "-0x8000",
	"-32768", "32767", "32768", "65535", "65536", "-65536", "0xFFFF", "0x10000", "1.5", "-2.5",
	"31.9", "1e3", "0x134", "4096", "100000", "-100000", "2147483647", "2147483648", "-2147483649",
	"4294967295", "4294967296", "1e10", "-1e10", "1e20", "-1e20", "1e300", "0.1", "3.14159",
	"0x40000000", "0xFFFFFFFF", "033", "1+2", "2*3+4", "(5)", "8/2", "7%3", "2^4", "1==1",
	"-(4)", "0-(3)", "10@ha", "0x12345678@l", "0x12345678@h", "0x1234@hi", "0x8000@ha"};

static const char* const symbolic[] = {
	"foo", "bar+4", "_sym", "foo@ha", "foo@l", "lt", "gt", "eq", "so", "cr1", "4*cr1+eq",
	"4*cr7+so", "cr0", "4*cr8", "eq+1", "lt-1", "x", "1+", "(", ")", "*", "", " ",
	".", ".+8", ".-4", ".+0x10", ".+3", ".+32768", ".-32768", ".+33554432", ".-33554432",
	".+0x2000000", ".+33554428", ".+33554432", ".-33554436", ".+32764", ".-32772", ".foo", ".+foo", "0x100", "foo(r3)", "0x20(r3)", "-4(r1)", "(r3)", "0(r0)",
	"8(r32)", "8(f3)", "8 (r3)", "8(r3) ", "8( r3)", "32768(r3)", "-32769(r3)", "foo@l(r3)", "8(",
	"8)", "8r3)", "((r3))", "1+(r3)",
	"\"text\"", "\"a\\nb\"", "\"\\x41\\x42\"", "\"\\X4a\"", "\"\\x\"", "\"\\q\"", "\"a\\\\\"",
	"\"no end", "\"\"", "\"a,b\"", "\"\\\"\"", "\"\\'\\t\\r\""};

// an operand of some kind
static std::string operand()
{
	switch (rnd() % 5)
	{
	case 0:
	case 1:
		return pick(registers);
	case 2:
		return pick(numbers);
	case 3:
		return pick(symbolic);
	default:
		{
			std::string s = pick(numbers);
			s += rnd() % 2 ? pick(numbers) : pick(registers);
			return s;
		}
	}
}

static std::string line()
{
	std::string s;
	if (rnd() % 4 == 0)
		s += rnd() % 2 ? "  " : "\t";
	s += pick(mnemonics);
	switch (rnd() % 12)
	{
	case 0: s += "+"; break;
	case 1: s += "-"; break;
	case 2: s += "+-"; break;
	default: break;
	}
	unsigned count = rnd() % 7;
	if (count == 6)
		count = rnd() % 12;
	for (unsigned i = 0; i < count; i++)
	{
		if (i == 0)
			s += rnd() % 8 ? " " : "\t";
		else
			s += rnd() % 4 ? ", " : (rnd() % 2 ? "," : " ,\t");
		s += operand();
	}
	switch (rnd() % 10)
	{
	case 0: s += " # comment, r3"; break;
	case 1: s += "   "; break;
	case 2: s += ","; break;
	default: break;
	}
	return s;
}

// A mnemonic with operands of the kinds it takes, mostly in range: r a
// GPR, f an FPR, c a CR field, i a 16-bit immediate, u a 5-bit one, s an
// SPR, m a memory operand, b a branch target, x a CR bit, o a BO value
struct shaped
{
	const char* name;
	const char* shape;
};
static const shaped shapes[] = {
	{"addi", "rri"}, {"subi", "rri"}, {"addis", "rri"}, {"addic", "rri"}, {"addic.", "rri"}, {"add", "rrr"},
	{"add.", "rrr"}, {"subf", "rrr"}, {"subfc.", "rrr"}, {"subfe", "rrr"}, {"subfic", "rri"}, {"sub", "rrr"},
	{"sub.", "rrr"}, {"mulli", "rri"}, {"mullw.", "rrr"}, {"mulhwu", "rrr"}, {"divw", "rrr"}, {"divwu.", "rrr"},
	{"and", "rrr"}, {"andc.", "rrr"}, {"or", "rrr"}, {"or.", "rrr"}, {"orc", "rrr"}, {"xor", "rrr"}, {"nor", "rrr"},
	{"not", "rr"}, {"not.", "rr"}, {"neg", "rr"}, {"neg.", "rr"}, {"andi.", "rri"}, {"andis.", "rri"}, {"ori", "rri"},
	{"oris", "rri"}, {"xori", "rri"}, {"xoris", "rri"}, {"cntlzw", "rr"}, {"extsb.", "rr"}, {"extsh", "rr"},
	{"sraw", "rrr"}, {"srawi", "rru"}, {"srawi.", "rru"}, {"slw", "rrr"}, {"srw.", "rrr"}, {"rlwinm", "rruuu"},
	{"rlwinm.", "rruuu"}, {"rlwimi", "rruuu"}, {"extlwi", "rruu"}, {"extlwi.", "rruu"}, {"extrwi", "rruu"},
	{"rotlwi", "rru"}, {"rotlwi.", "rru"}, {"rotrwi", "rru"}, {"rotrwi.", "rru"}, {"slwi", "rru"}, {"slwi.", "rru"},
	{"srwi", "rru"}, {"clrlwi", "rru"}, {"clrrwi.", "rru"}, {"rlwnm", "rrruu"}, {"rotlw", "rrr"}, {"rotlw.", "rrr"},
	{"cmpwi", "ri"}, {"cmpwi", "cri"}, {"cmplwi", "ri"}, {"cmplwi", "cri"}, {"cmpw", "rr"}, {"cmpw", "crr"},
	{"cmplw", "crr"}, {"mr", "rr"}, {"mr.", "rr"}, {"mfspr", "rs"}, {"mtspr", "sr"}, {"lmw", "rm"}, {"lwz", "rm"},
	{"lwzu", "rm"}, {"lwzx", "rrr"}, {"lwzux", "rrr"}, {"lhz", "rm"}, {"lha", "rm"}, {"lbz", "rm"}, {"stmw", "rm"},
	{"stw", "rm"}, {"stwu", "rm"}, {"stwx", "rrr"}, {"sth", "rm"}, {"stb", "rm"}, {"lwbrx", "rrr"}, {"stswi", "rru"},
	{"lwarx", "rrr"}, {"stwcx.", "rrr"}, {"b", "b"}, {"ba", "b"}, {"bl", "b"}, {"bla", "b"}, {"bc", "oxb"},
	{"bne", "b"}, {"bne", "cb"}, {"beq", "b"}, {"bge", "cb"}, {"bgt", "b"}, {"blt", "b"}, {"ble", "cb"},
	{"bdz", "b"}, {"bdnz", "b"}, {"bnl", "b"}, {"bng", "cb"}, {"blr", ""}, {"blrl", ""}, {"bltlr", ""},
	{"blelr", "c"}, {"beqlr", "c"}, {"bgelr", ""}, {"bnelr", "c"}, {"bdnzlr", ""}, {"bctr", ""}, {"bctrl", ""},
	{"cror", "xxx"}, {"crxor", "xxx"}, {"creqv", "xxx"}, {"crnor", "xxx"}, {"crand", "xxx"}, {"crandc", "xxx"},
	{"lfs", "fm"}, {"lfsu", "fm"}, {"lfsx", "frr"}, {"lfd", "fm"}, {"lfdux", "frr"}, {"stfs", "fm"}, {"stfd", "fm"},
	{"stfsx", "frr"}, {"stfiwx", "frr"}, {"fmr", "ff"}, {"fabs", "ff"}, {"fneg", "ff"}, {"frsp", "ff"},
	{"frsqrte", "ff"}, {"fadd", "fff"}, {"fadds", "fff"}, {"fsub", "fff"}, {"fmul", "fff"}, {"fmuls", "fff"},
	{"fdiv", "fff"}, {"fmadd", "ffff"}, {"fnmsubs", "ffff"}, {"fctiwz", "ff"}, {"fcmpu", "ff"}, {"fcmpu", "cff"},
	{"fcmpo", "cff"}, {"ps_merge00", "fff"}, {"ps_merge11", "fff"}, {"ps_add", "fff"}, {"ps_mul", "fff"},
	{"ps_madd", "ffff"}, {"ps_nmsub", "ffff"}, {"isync", ""}, {"mfcr", "r"}, {"mtcrf", "ir"}, {"mcrf", "cc"},
	{"nop", ""}, {"li", "ri"}, {"lis", "ri"}, {"mflr", "r"}, {"mtlr", "r"}, {"mfctr", "r"}, {"mtctr", "r"},
	{".float", "iii"}, {".double", "ii"}, {".int", "iii"}, {".short", "ii"}, {".byte", "iii"}, {".align", "u"}};

static std::string shaped_operand(char k)
{
	char buf[64];
	switch (k)
	{
	case 'r': snprintf(buf, sizeof(buf), rnd() % 16 ? "r%u" : "R%u", rnd() % 32); return buf;
	case 'f': snprintf(buf, sizeof(buf), "f%u", rnd() % 32); return buf;
	case 'c': snprintf(buf, sizeof(buf), "cr%u", rnd() % 8); return buf;
	case 'u': snprintf(buf, sizeof(buf), "%u", rnd() % 33); return buf;
	case 's': snprintf(buf, sizeof(buf), "spr%u", rnd() % 1024); return buf;
	case 'o': snprintf(buf, sizeof(buf), "%u", rnd() % 32); return buf;
	case 'x':
		if (rnd() % 2)
			return pick(symbolic);
		snprintf(buf, sizeof(buf), "4*cr%u+%s", rnd() % 8, rnd() % 2 ? "eq" : "lt");
		return buf;
	case 'm':
		if (rnd() % 4 == 0)
			snprintf(buf, sizeof(buf), "%s(r%u)", rnd() % 2 ? "foo@l" : "sym", rnd() % 32);
		else
			snprintf(buf, sizeof(buf), "%d(r%u)", (int)(rnd() % 70000) - 35000, rnd() % 32);
		return buf;
	case 'b':
		if (rnd() % 3 == 0)
			return rnd() % 2 ? "target" : "_func+4";
		snprintf(buf, sizeof(buf), ".%+d", ((int)(rnd() % 100000) - 50000) * (rnd() % 8 ? 4 : 1));
		return buf;
	default: /* i */
		switch (rnd() % 4)
		{
		case 0: return pick(numbers);
		case 1: return rnd() % 2 ? "sym@ha" : "sym@l";
		default: snprintf(buf, sizeof(buf), "%d", (int)(rnd() % 70000) - 35000); return buf;
		}
	}
}

static std::string shaped_line()
{
	const shaped& sh = shapes[rnd() % (sizeof(shapes) / sizeof(shapes[0]))];
	std::string s = sh.name;
	if (sh.name[0] == 'b' && rnd() % 4 == 0)
		s += rnd() % 2 ? "+" : "-";
	for (const char* k = sh.shape; *k; k++)
	{
		s += k == sh.shape ? " " : ", ";
		s += shaped_operand(*k);
	}
	return s;
}

static bool same(const asm_result& a, const asm_result& b)
{
	if (a.ok != b.ok || a.data != b.data || a.error != b.error || a.relocs.size() != b.relocs.size()
		|| a.alignment != b.alignment || a.padding != b.padding || a.va_aligned != b.va_aligned)
		return false;
	for (size_t i = 0; i < a.relocs.size(); i++)
	{
		const asm_reloc_result &x = a.relocs[i], &y = b.relocs[i];
		if (x.type != y.type || x.expr != y.expr || x.byte_offset != y.byte_offset
			|| x.bit_offset != y.bit_offset || x.bit_count != y.bit_count)
			return false;
	}
	return true;
}

static void report(const char* text, uint32_t va, bool no_align, const asm_result& o, const asm_result& c)
{
	if (failures++ > 20)
		return;
	fprintf(stderr, "differs: \"%s\" va %08x%s\n", text, va, no_align ? " no-align" : "");
	fprintf(stderr, "  old: ok %d threw %d data %zu relocs %zu align %u/%u/%08x error \"%s\"\n", o.ok, o.threw,
			o.data.size(), o.relocs.size(), o.alignment, o.padding, o.va_aligned, o.error.c_str());
	fprintf(stderr, "  C:   ok %d data %zu relocs %zu align %u/%u/%08x error \"%s\"\n", c.ok, c.data.size(),
			c.relocs.size(), c.alignment, c.padding, c.va_aligned, c.error.c_str());
}

static void compare(const std::string& text, uint32_t va, bool no_align)
{
	asm_result o, c;
	oracle_assemble(text.c_str(), va, no_align, o);
	c_assemble(text.c_str(), va, no_align, c);
	compared++;
	if (o.ok)
		assembled++;
	if (o.threw)
	{
		// a bad shift or mask operand: the old parser's exception got out;
		// the C says the expression is not valid
		threw++;
		const std::string tail = "' is not a valid expression";
		if (c.ok || c.error.size() < tail.size() || c.error.compare(c.error.size() - tail.size(), tail.size(), tail) != 0)
			report(text.c_str(), va, no_align, o, c);
		return;
	}
	if (!same(o, c))
		report(text.c_str(), va, no_align, o, c);
}

static bool same(const dis_result& a, const dis_result& b)
{
	if (a.code != b.code || a.mask != b.mask || a.hint != b.hint)
		return false;
	for (int i = 0; i < 5; i++)
		if (a.op[i].type != b.op[i].type || a.op[i].reg != b.op[i].reg || a.op[i].imm != b.op[i].imm
			|| a.op[i].is_signed != b.op[i].is_signed || a.op[i].width != b.op[i].width)
			return false;
	return true;
}

static unsigned long disassembled, known;

static void compare_dis(uint32_t va, uint32_t opcode)
{
	dis_result o, c;
	oracle_disassemble(va, opcode, o);
	c_disassemble(va, opcode, c);
	disassembled++;
	if (o.code != 0)
		known++;
	if (!same(o, c) && failures++ < 20)
		fprintf(stderr, "disassembly differs: %08x at %08x: old %u mask %x, C %u mask %x\n", opcode, va, o.code,
				o.mask, c.code, c.mask);
}

int main()
{
	int oc = 0, cc = 0;
	const int of = oracle_kat(&oc);
	const int cf = c_kat(&cc);
	// the old self-test, as it never ran: on the old code and on the C
	if (of || cf || oc != cc || oc < 1000)
	{
		fprintf(stderr, "self-test: old %d of %d failed, C %d of %d\n", of, oc, cf, cc);
		failures++;
	}

	for (uint32_t op = 0; op < 260; op++)
		if (strcmp(oracle_name(op), c_name(op)) != 0)
		{
			fprintf(stderr, "name of %u: old %s, C %s\n", op, oracle_name(op), c_name(op));
			failures++;
		}

	for (unsigned i = 0; i < 400000; i++)
	{
		const uint32_t va = rnd() % 4 ? (rnd() & ~3u) : rnd();
		compare(line(), va, rnd() % 8 == 0);
		compare(shaped_line(), va, rnd() % 8 == 0);
	}

	// opcodes: any, and ones the assembler gave, a bit flipped
	for (unsigned i = 0; i < 400000; i++)
		compare_dis(rnd(), rnd());
	for (unsigned i = 0; i < 300000; i++)
	{
		asm_result r;
		const std::string text = rnd() % 4 ? shaped_line() : line();
		if (!c_assemble(text.c_str(), 0, false, r) || r.data.size() != 4)
			continue;
		uint32_t opcode = ((uint32_t)r.data[0] << 24) | ((uint32_t)r.data[1] << 16) | ((uint32_t)r.data[2] << 8) | r.data[3];
		compare_dis(0x02000000, opcode);
		compare_dis(0x02000000, opcode ^ (1u << (rnd() % 32)));
	}

	printf("ppc_asm: self-test %d checks, %lu lines compared (%lu assembled, %lu threw before), %lu opcodes disassembled (%lu known)\n",
		   cc, compared, assembled, threw, disassembled, known);
	if (failures)
	{
		printf("asm_test: %d failure(s)\n", failures);
		return 1;
	}
	printf("asm_test: all passed\n");
	return 0;
}
