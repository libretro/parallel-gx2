// uam, deko3d's GLSL compiler, as the deko3d renderer runs it (dk_uam.h):
// the module DekoCompiler::OutputDksh writes to a file, written to memory
// (test/deko3d_shaders compares the two of one compile).
// Its parts are DekoCompiler's own, taken with explicit instantiations of
// member pointers (which access does not apply to), as uam has no call that
// hands the module over.

#include "Cafe/HW/Latte/Renderer/Deko3D/dk_uam.h"

#include <cstring>

#include "compiler_iface.h"

namespace
{
	template<typename Tag, typename Tag::type M>
	struct Member
	{
		friend typename Tag::type Of(Tag) { return M; }
	};

#define DK_UAM_MEMBER(name, field, T) \
	struct name { typedef T DekoCompiler::*type; friend type Of(name); }; \
	template struct Member<name, &DekoCompiler::field>

	DK_UAM_MEMBER(StageOf, m_stage, pipeline_stage);
	DK_UAM_MEMBER(CodeOf, m_code, void*);
	DK_UAM_MEMBER(CodeSizeOf, m_codeSize, uint32_t);
	DK_UAM_MEMBER(DataOf, m_data, void*);
	DK_UAM_MEMBER(DataSizeOf, m_dataSize, uint32_t);
	DK_UAM_MEMBER(ShaderHeaderOf, m_nvsh, NvShaderHeader);
	DK_UAM_MEMBER(ProgramHeaderOf, m_dkph, DkshProgramHeader);
#undef DK_UAM_MEMBER

	constexpr uint32_t Align256(uint32_t v) { return (v + 0xFF) & ~0xFFu; }

	void Message(char* err, size_t cap, const char* text)
	{
		if (!err || !cap)
			return;
		std::strncpy(err, text, cap - 1);
		err[cap - 1] = '\0';
	}
}

extern "C" size_t dk_uam_compile(enum dk_glsl_stage stage, const char* glsl, void* out, size_t cap, char* err, size_t err_cap)
{
	return dk_uam_compile_beside(stage, glsl, out, cap, nullptr, err, err_cap);
}

extern "C" size_t dk_uam_compile_beside(enum dk_glsl_stage stage, const char* glsl, void* out, size_t cap, const char* file,
	char* err, size_t err_cap)
{
	const pipeline_stage ps = stage == DK_GLSL_FRAGMENT ? pipeline_stage_fragment
		: stage == DK_GLSL_GEOMETRY ? pipeline_stage_geometry : pipeline_stage_vertex;
	DekoCompiler c(ps);
	if (!c.CompileGlsl(glsl))
	{
		Message(err, err_cap, "uam refused the stage");
		return 0;
	}
	const uint32_t codeSize = c.*Of(CodeSizeOf{});
	const uint32_t dataSize = c.*Of(DataSizeOf{});
	const bool graphics = c.*Of(StageOf{}) != pipeline_stage_compute;
	// as OutputDksh lays it out: the header and the program's, then the
	// code after the shader header at 0x80 - its size, then the constants
	DkshHeader hdr = {};
	hdr.magic = DKSH_MAGIC;
	hdr.header_sz = sizeof(DkshHeader);
	hdr.control_sz = Align256(sizeof(DkshHeader) + sizeof(DkshProgramHeader));
	hdr.code_sz = Align256((graphics ? 0x80 : 0x00) + codeSize) + Align256(dataSize);
	hdr.programs_off = sizeof(DkshHeader);
	hdr.num_programs = 1;
	const size_t total = (size_t)hdr.control_sz + hdr.code_sz;
	if (total > cap)
	{
		Message(err, err_cap, "no room for the module");
		return 0;
	}
	uint8_t* p = (uint8_t*)out;
	std::memset(p, 0, total);
	std::memcpy(p, &hdr, sizeof(hdr));
	const DkshProgramHeader& dkph = c.*Of(ProgramHeaderOf{});
	std::memcpy(p + sizeof(hdr), &dkph, sizeof(dkph));
	uint8_t* code = p + hdr.control_sz;
	if (graphics)
	{
		// the filler OutputDksh writes before the shader header, so that a
		// module is the file's octet for octet
		static const char filler[0x80 - sizeof(NvShaderHeader)] = "lol nvidia why did you make us waste space here";
		std::memcpy(code, filler, sizeof(filler));
		const NvShaderHeader& nvsh = c.*Of(ShaderHeaderOf{});
		std::memcpy(code + 0x80 - sizeof(nvsh), &nvsh, sizeof(nvsh));
		code += 0x80;
	}
	std::memcpy(code, c.*Of(CodeOf{}), codeSize);
	if (dataSize)
		std::memcpy(p + hdr.control_sz + Align256((graphics ? 0x80 : 0x00) + codeSize), c.*Of(DataOf{}), dataSize);
	// the same compile written by uam itself, for the tests
	if (file)
		c.OutputDksh(file);
	return total;
}
