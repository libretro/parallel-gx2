#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "Cafe/HW/Latte/Core/gs_copy_parse.h"

// the parse itself, in C (gs_copy_parse.c), into the same layout
static_assert(sizeof(LatteParsedGSCopyShader) == sizeof(gs_copy_shader_t), "the parsed copy shader's layout");
static_assert(offsetof(LatteParsedGSCopyShader, numParam) == offsetof(gs_copy_shader_t, num_params), "the parsed copy shader's layout");
static_assert(offsetof(LatteParsedGSCopyShader, list_streamWrites) == offsetof(gs_copy_shader_t, writes), "the parsed copy shader's layout");
static_assert(offsetof(LatteParsedGSCopyShader, list_streamWrites.count) == offsetof(gs_copy_shader_t, num_writes), "the parsed copy shader's layout");
static_assert(sizeof(LatteGSCopyShaderStreamWrite_t) == sizeof(gs_copy_stream_write_t), "a stream write's layout");
static_assert(offsetof(LatteGSCopyShaderStreamWrite_t, offset) == offsetof(gs_copy_stream_write_t, offset) &&
	offsetof(LatteGSCopyShaderStreamWrite_t, memWriteCompMask) == offsetof(gs_copy_stream_write_t, mem_write_comp_mask), "a stream write's layout");
static_assert(GPU7_COPY_SHADER_MAX_PARAMS == GS_COPY_MAX_PARAMS && GPU7_COPY_SHADER_MAX_STREAM_WRITES == GS_COPY_MAX_STREAM_WRITES, "the limits");

bool LatteGSCopyShaderParser_parse(LatteParsedGSCopyShader* shaderContext, uint8* programData, uint32 programSize)
{
	int unknown;
	const int r = gs_copy_parse(reinterpret_cast<gs_copy_shader_t*>(shaderContext), programData, programSize, &unknown);
	if (unknown >= 0)
		cemuLog_log(LogType::Force, "Copyshader: Unknown 23_7 clause 0x{:x} found", unknown);
	if (r == GS_COPY_WRITES)
		cemuLog_log(LogType::Force, "Copyshader: more than {} stream writes", GPU7_COPY_SHADER_MAX_STREAM_WRITES);
	else if (r == GS_COPY_PAST_PROGRAM)
		cemuLog_log(LogType::Force, "Copyshader: a fetch clause past the program's end");
	return r == GS_COPY_OK;
}

bool LatteGSCopyShaderParser_getExportTypeByOffset(LatteParsedGSCopyShader* shaderContext, uint32 offset, uint32* exportType, uint32* exportParam)
{
	return gs_copy_export_by_offset(reinterpret_cast<const gs_copy_shader_t*>(shaderContext), offset, exportType, exportParam);
}
