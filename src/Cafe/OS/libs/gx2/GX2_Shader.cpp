#include "Cafe/OS/common/OSCommon.h"
#include "GX2.h"
#include "GX2_Shader.h"
#include "GX2_Misc.h"
#include "Cafe/OS/libs/coreinit/coreinit_Misc.h"
#include "Cafe/HW/Latte/Core/LatteConst.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/ISA/LatteInstructions.h"
#include "Cafe/OS/libs/gx2/gx2_fetch.h"
#include "Cafe/OS/libs/gx2/gx2_shdr.h"

namespace GX2
{
	using namespace Latte;

	struct GX2AttribDescription
	{
		/* +0x00 */ uint32 location;
		/* +0x04 */ uint32 buffer;
		/* +0x08 */ uint32be offset;
		/* +0x0C */ uint32 format;
		/* +0x10 */ uint32 indexType;
		/* +0x14 */ uint32 aluDivisor;
		/* +0x18 */ uint32 destSel;
		/* +0x1C */ betype<LatteConst::VertexFetchEndianMode> endianSwap;
	};

	static_assert(sizeof(GX2AttribDescription) == 0x20);
	static_assert(sizeof(betype<LatteConst::VertexFetchEndianMode>) == 0x4);

	// the fetch shader built in C (gx2_fetch.c), on the guest's structs
	static_assert(sizeof(GX2FetchShader) == GX2FS_SIZE && sizeof(GX2AttribDescription) == GX2FS_ATTRIB_SIZE, "the fetch shader's layout");

	uint32 GX2CalcFetchShaderSizeEx(uint32 attributeCount, GX2FetchShader::FetchShaderType fetchShaderType, uint32 tessellationMode)
	{
		cemu_assert_debug(fetchShaderType == GX2FetchShader::FetchShaderType::NO_TESSELATION); // other types are todo
		cemu_assert_debug(tessellationMode == 0); // other modes are todo
		return gx2fs_size(attributeCount);
	}

	void GX2InitFetchShaderEx(GX2FetchShader* fetchShader, void* programBufferOut, uint32 attributeCount, GX2AttribDescription* attributeDescription, GX2FetchShader::FetchShaderType fetchShaderType, uint32 tessellationMode)
	{
		cemu_assert_debug(fetchShaderType == GX2FetchShader::FetchShaderType::NO_TESSELATION);
		cemu_assert_debug(tessellationMode == 0);
		if (!fetchShader || !programBufferOut || (attributeCount != 0 && !attributeDescription))
			return;
		gx2fs_init((uint8_t*)fetchShader, (uint8_t*)programBufferOut, memory_getVirtualOffsetFromPointer(programBufferOut), attributeCount,
			(const uint8_t*)attributeDescription);
	}

	uint32 GX2GetVertexShaderGPRs(GX2VertexShader* vertexShader)
	{
		return vertexShader->regs.SQ_PGM_RESOURCES_VS.value().get_NUM_GPRS();
	}

	uint32 GX2GetVertexShaderStackEntries(GX2VertexShader* vertexShader)
	{
		return vertexShader->regs.SQ_PGM_RESOURCES_VS.value().get_NUM_STACK_ENTRIES();
	}

	uint32 GX2GetPixelShaderGPRs(GX2PixelShader_t* pixelShader)
	{
		return _swapEndianU32(pixelShader->regs[0])&0xFF;
	}

	uint32 GX2GetPixelShaderStackEntries(GX2PixelShader_t* pixelShader)
	{
		// the second byte of SQ_PGM_RESOURCES_PS, as the vertex shader's
		return gx2fs_ps_stack_entries(_swapEndianU32(pixelShader->regs[0]));
	}

	// the words of gx2_shdr.c into the command buffer
	static void _GX2SubmitShaderWords(const uint32* words, uint32 count)
	{
		GX2ReserveCmdSpace(count);
		for (uint32 i = 0; i < count; i++)
			gx2WriteGather_submitU32AsBE(words[i]);
	}

	void GX2SetFetchShader(GX2FetchShader* fetchShaderPtr)
	{
		if (!fetchShaderPtr)
			return;
		cemu_assert_debug((_swapEndianU32(fetchShaderPtr->shaderPtr) & 0xFF) == 0);
		uint32 words[GX2SH_FS_WORDS];
		_GX2SubmitShaderWords(words, gx2sh_fs_words(words, (const uint8_t*)fetchShaderPtr));
	}

	static_assert(sizeof(GX2VertexShader) == 0x134 && offsetof(GX2VertexShader, rBuffer) == 0x124, "the vertex shader's layout");

	void GX2SetVertexShader(GX2VertexShader* vertexShader)
	{
		if (!vertexShader)
			return;
		uint32 programSize;
		MPTR programAddr = gx2sh_vs_program((const uint8_t*)vertexShader, &programSize);
		cemu_assert_debug(programAddr != 0);
		cemu_assert_debug(programSize != 0);
		cemu_assert_debug(vertexShader->regs.SPI_VS_OUT_CONFIG.value().get_VS_PER_COMPONENT() == false); // not handled on the GPU side
		uint32 words[GX2SH_VS_MAX];
		_GX2SubmitShaderWords(words, gx2sh_vs_words(words, (const uint8_t*)vertexShader, memory_virtualToPhysical(programAddr)));
	}

	void _GX2SubmitUniformReg(uint32 offsetRegBase, uint32 aluRegisterOffset, uint32be* dataWords, uint32 sizeInU32s)
	{
		int special;
		uint32 count = gx2sh_ureg_count(offsetRegBase, aluRegisterOffset, sizeInU32s, &special);
		if (special)
		{
			cemuLog_logDebugOnce(LogType::Force, "_GX2SubmitUniformReg(): Unhandled loop const special case or invalid offset");
			return;
		}
		if ((aluRegisterOffset + sizeInU32s) > 0x400 || (sizeInU32s & 3) != 0)
			cemuLog_logOnce(LogType::APIErrors, "GX2Set*UniformReg offset {} size {} must be a multiple of 4 within 1024", aluRegisterOffset, sizeInU32s);
		sizeInU32s = count;
		if (sizeInU32s && !dataWords)
			return;
		GX2ReserveCmdSpace(2 + sizeInU32s);
		gx2WriteGather_submit(pm4HeaderType3(IT_SET_ALU_CONST, 1 + sizeInU32s), offsetRegBase + aluRegisterOffset);
		gx2WriteGather_submitU32AsLEArray((uint32*)dataWords, sizeInU32s);
	}

	void GX2SetVertexUniformReg(uint32 offset, uint32 sizeInU32s, uint32be* values)
	{
		_GX2SubmitUniformReg(0x400, offset, values, sizeInU32s);
	}

	void GX2SetPixelUniformReg(uint32 offset, uint32 sizeInU32s, uint32be* values)
	{
		_GX2SubmitUniformReg(0, offset, values, sizeInU32s);
	}

	void GX2SetShaderModeEx(GX2_SHADER_MODE mode, uint32 shaderGprsVS, uint32 shaderStackVS, uint32 shaderGprsGS, uint32 shaderStackGS, uint32 shaderGprsPS, uint32 shaderStackPS)
	{
		if (static_cast<uint32>(mode) > static_cast<uint32>(GX2_SHADER_MODE::COMPUTE_SHADER))
		{
			cemu_assert_suspicious();
			return;
		}
		bool setThreadGrouping = mode != GX2_SHADER_MODE::COMPUTE_SHADER && coreinit::__OSGetProcessSDKVersion() >= 21104;
		uint32 words[GX2SH_MODE_MAX];
		_GX2SubmitShaderWords(words, gx2sh_mode_words(words, (uint32)mode, shaderGprsVS, shaderStackVS, shaderGprsGS, shaderStackGS,
			shaderGprsPS, shaderStackPS, setThreadGrouping));
		if (mode != GX2_SHADER_MODE::UNIFORM_REGISTER)
			GX2Invalidate(GX2InvalidationFlag::GPU_SHADER, MPTR_NULL, 0xFFFFFFFF);
	}

	void GX2ShaderInit()
	{
		cafeExportRegister("gx2", GX2CalcFetchShaderSizeEx, LogType::GX2);
		cafeExportRegister("gx2", GX2InitFetchShaderEx, LogType::GX2);

		cafeExportRegister("gx2", GX2GetVertexShaderGPRs, LogType::GX2);
		cafeExportRegister("gx2", GX2GetVertexShaderStackEntries, LogType::GX2);
		cafeExportRegister("gx2", GX2GetPixelShaderGPRs, LogType::GX2);
		cafeExportRegister("gx2", GX2GetPixelShaderStackEntries, LogType::GX2);
		cafeExportRegister("gx2", GX2SetFetchShader, LogType::GX2);
		cafeExportRegister("gx2", GX2SetVertexShader, LogType::GX2);

		cafeExportRegister("gx2", GX2SetVertexUniformReg, LogType::GX2);
		cafeExportRegister("gx2", GX2SetPixelUniformReg, LogType::GX2);

		cafeExportRegister("gx2", GX2SetShaderModeEx, LogType::GX2);
	}
}
