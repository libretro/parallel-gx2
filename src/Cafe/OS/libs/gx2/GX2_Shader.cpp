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

	void GX2SetFetchShader(GX2FetchShader* fetchShaderPtr)
	{
		GX2ReserveCmdSpace(11);
		cemu_assert_debug((_swapEndianU32(fetchShaderPtr->shaderPtr) & 0xFF) == 0);

		gx2WriteGather_submit(
				// setup fetch shader
				pm4HeaderType3(IT_SET_CONTEXT_REG, 1+5),
				Latte::REGADDR::SQ_PGM_START_FS-0xA000,
				_swapEndianU32(fetchShaderPtr->shaderPtr)>>8,
				_swapEndianU32(fetchShaderPtr->shaderSize)>>3,
				0x10000, // ukn (ring buffer size?)
				0x10000, // ukn (ring buffer size?)
				fetchShaderPtr->reg_SQ_PGM_RESOURCES_FS,

				// write instance step
				pm4HeaderType3(IT_SET_CONTEXT_REG, 1+2),
				Latte::REGADDR::VGT_INSTANCE_STEP_RATE_0-0xA000,
				fetchShaderPtr->divisors[0],
				fetchShaderPtr->divisors[1]);
	}

	void GX2SetVertexShader(GX2VertexShader* vertexShader)
	{
		uint32 numOutputIds = vertexShader->regs.vsOutIdTableSize;
		numOutputIds = std::min<uint32>(numOutputIds, 0xA);
		uint32 vsSemanticTableSize = vertexShader->regs.semanticTableSize;

		uint32 reserveSize = 31;
		if (vertexShader->shaderMode == GX2_SHADER_MODE::GEOMETRY_SHADER)
		{
			reserveSize += 7;
		}
		else
		{
			reserveSize += 18;
			reserveSize += numOutputIds;
			if (vertexShader->usesStreamOut != 0)
				reserveSize += 2+12;
		}
		if (vsSemanticTableSize > 0)
		{
			reserveSize += 5 + vsSemanticTableSize;
		}
		GX2ReserveCmdSpace(reserveSize);

		MPTR shaderProgramAddr;
		uint32 shaderProgramSize;
		if (vertexShader->shaderPtr)
		{
			// without R API
			shaderProgramAddr = vertexShader->shaderPtr.GetMPTR();
			shaderProgramSize = vertexShader->shaderSize;
		}
		else
		{
			shaderProgramAddr = vertexShader->rBuffer.GetVirtualAddr();
			shaderProgramSize = vertexShader->rBuffer.GetSize();
		}

		cemu_assert_debug(shaderProgramAddr != 0);
		cemu_assert_debug(shaderProgramSize != 0);

		if (vertexShader->shaderMode == GX2_SHADER_MODE::GEOMETRY_SHADER)
		{
			// in geometry shader mode the vertex shader is written to _ES register and almost all vs control registers are set by GX2SetGeometryShader
			gx2WriteGather_submit(
					pm4HeaderType3(IT_SET_CONTEXT_REG, 6),
					Latte::REGADDR::SQ_PGM_START_ES-0xA000,
					memory_virtualToPhysical(shaderProgramAddr)>>8,
					shaderProgramSize>>3,
					0x100000,
					0x100000,
					vertexShader->regs.SQ_PGM_RESOURCES_VS); // SQ_PGM_RESOURCES_VS/SQ_PGM_RESOURCES_ES
		}
		else
		{
			gx2WriteGather_submit(
					/* vertex shader program */
					pm4HeaderType3(IT_SET_CONTEXT_REG, 6),
					Latte::REGADDR::SQ_PGM_START_VS-0xA000,
					memory_virtualToPhysical(shaderProgramAddr)>>8, // physical address
					shaderProgramSize>>3,
					0x100000,
					0x100000,
					vertexShader->regs.SQ_PGM_RESOURCES_VS, // SQ_PGM_RESOURCES_VS/ES
					/* primitive id enable */
					pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
					Latte::REGADDR::VGT_PRIMITIVEID_EN-0xA000,
					vertexShader->regs.VGT_PRIMITIVEID_EN,
					/* output config */
					pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
					Latte::REGADDR::SPI_VS_OUT_CONFIG-0xA000,
					vertexShader->regs.SPI_VS_OUT_CONFIG,
					/* PA_CL_VS_OUT_CNTL */
					pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
					Latte::REGADDR::PA_CL_VS_OUT_CNTL-0xA000,
					vertexShader->regs.PA_CL_VS_OUT_CNTL
					);

			cemu_assert_debug(vertexShader->regs.SPI_VS_OUT_CONFIG.value().get_VS_PER_COMPONENT() == false); // not handled on the GPU side

			gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 1+numOutputIds));
			gx2WriteGather_submitU32AsBE(Latte::REGADDR::SPI_VS_OUT_ID_0-0xA000);
			for(uint32 i=0; i<numOutputIds; i++)
				gx2WriteGather_submitU32AsBE(vertexShader->regs.LATTE_SPI_VS_OUT_ID_N[i].value().getRawValue());

			// todo: SQ_PGM_CF_OFFSET_VS
			// todo: VGT_STRMOUT_BUFFER_EN
			// stream out
			if (vertexShader->usesStreamOut != 0)
			{
				// stride 0
				gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::VGT_STRMOUT_VTX_STRIDE_0-0xA000,
				vertexShader->streamOutVertexStride[0]>>2,
				// stride 1
				pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::VGT_STRMOUT_VTX_STRIDE_1-0xA000,
				vertexShader->streamOutVertexStride[1]>>2,
				// stride 2
				pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::VGT_STRMOUT_VTX_STRIDE_2-0xA000,
				vertexShader->streamOutVertexStride[2]>>2,
				// stride 3
				pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::VGT_STRMOUT_VTX_STRIDE_3-0xA000,
				vertexShader->streamOutVertexStride[3]>>2);
			}
		}
		// update semantic table
		if (vsSemanticTableSize > 0)
		{
			gx2WriteGather_submit(
					pm4HeaderType3(IT_SET_CONTEXT_REG, 1+1),
					Latte::REGADDR::SQ_VTX_SEMANTIC_CLEAR-0xA000,
					0xFFFFFFFF);
			if (vsSemanticTableSize == 0)
			{
				gx2WriteGather_submit(
						pm4HeaderType3(IT_SET_CONTEXT_REG, 1+1),
						Latte::REGADDR::SQ_VTX_SEMANTIC_0-0xA000,
						0xFFFFFFFF);
			}
			else
			{
				uint32* vsSemanticTable = (uint32*)vertexShader->regs.SQ_VTX_SEMANTIC_N;
				vsSemanticTableSize = std::min<uint32>(vsSemanticTableSize, 32);
				gx2WriteGather_submitU32AsBE(pm4HeaderType3(IT_SET_CONTEXT_REG, 1+vsSemanticTableSize));
				gx2WriteGather_submitU32AsBE(Latte::REGADDR::SQ_VTX_SEMANTIC_0-0xA000);
				gx2WriteGather_submitU32AsLEArray(vsSemanticTable, vsSemanticTableSize);
			}
		}
	}

	void _GX2SubmitUniformReg(uint32 offsetRegBase, uint32 aluRegisterOffset, uint32be* dataWords, uint32 sizeInU32s)
	{
		if(aluRegisterOffset&0x8000)
		{
			cemuLog_logDebugOnce(LogType::Force, "_GX2SubmitUniformReg(): Unhandled loop const special case or invalid offset");
			return;
		}
		if((aluRegisterOffset+sizeInU32s) > 0x400)
		{
			cemuLog_logOnce(LogType::APIErrors, "GX2SetVertexUniformReg values are out of range (offset {} + size {} must be equal or smaller than 1024)", aluRegisterOffset, sizeInU32s);
		}
		if( (sizeInU32s&3) != 0)
		{
			cemuLog_logOnce(LogType::APIErrors, "GX2Set*UniformReg must be called with a size that is a multiple of 4 (size: {:})", sizeInU32s);
			sizeInU32s &= ~3;
		}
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
		bool isGeometry = mode == GX2_SHADER_MODE::GEOMETRY_SHADER;
		bool isCompute = mode == GX2_SHADER_MODE::COMPUTE_SHADER;
		bool setThreadGrouping = !isCompute && coreinit::__OSGetProcessSDKVersion() >= 21104;
		GX2ReserveCmdSpace((isCompute ? 26 : isGeometry ? 8 : 11) + (setThreadGrouping ? 3 : 0));
		// geometry mode sets this in GX2SetGeometryShader
		if (!isGeometry)
		{
			Latte::LATTE_VGT_GS_MODE gsMode;
			if (isCompute)
			{
				gsMode.set_MODE(Latte::LATTE_VGT_GS_MODE::E_MODE::SCENARIO_G)
					.set_COMPUTE_MODE(Latte::LATTE_VGT_GS_MODE::E_COMPUTE_MODE::ON)
					.set_PARTIAL_THD_AT_EOI(true);
			}
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::VGT_GS_MODE - LATTE_REG_BASE_CONTEXT,
				gsMode);
		}

		Latte::LATTE_SQ_CONFIG sqConfig;
		sqConfig.set_DX9_CONSTS(mode == GX2_SHADER_MODE::UNIFORM_REGISTER)
			.set_ALU_INST_PREFER_VECTOR(true)
			.set_PS_PRIO(isCompute ? 0 : 3)
			.set_VS_PRIO(isCompute ? 1 : 2)
			.set_GS_PRIO(isCompute ? 2 : 1)
			.set_ES_PRIO(isCompute ? 3 : 0);
		uint32 threadResource = 0x04043088;
		Latte::LATTE_SQ_GPR_RESOURCE_MGMT_1 gprResource1;
		Latte::LATTE_SQ_GPR_RESOURCE_MGMT_2 gprResource2;
		Latte::LATTE_SQ_STACK_RESOURCE_MGMT_1 stackResource1;
		Latte::LATTE_SQ_STACK_RESOURCE_MGMT_2 stackResource2;
		if (isCompute)
		{
			threadResource = 0xBD010101;
			gprResource2.set_NUM_ES_GPRS(0xF8);
			stackResource2.set_NUM_ES_STACK_ENTRIES(0x100);
		}
		else
		{
			gprResource1.set_NUM_PS_GPRS(shaderGprsPS);
			stackResource1.set_NUM_PS_STACK_ENTRIES(shaderStackPS);
			if (isGeometry)
			{
				// in geometry shader mode, the VS runs in ES and VS runs the geometry copy shader
				gprResource1.set_NUM_VS_GPRS(0x40);
				gprResource2.set_NUM_GS_GPRS(shaderGprsGS).set_NUM_ES_GPRS(shaderGprsVS);
				stackResource2.set_NUM_GS_STACK_ENTRIES(shaderStackGS).set_NUM_ES_STACK_ENTRIES(shaderStackVS);
				threadResource = 0x1C08207C;
			}
			else
			{
				gprResource1.set_NUM_VS_GPRS(shaderGprsVS);
				stackResource1.set_NUM_VS_STACK_ENTRIES(shaderStackVS);
			}
		}

		gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONFIG_REG, 7),
			Latte::REGADDR::SQ_CONFIG - LATTE_REG_BASE_CONFIG,
			sqConfig, gprResource1.getRawValue() | 0x40000000,
			gprResource2, threadResource, stackResource1, stackResource2);

		if (isCompute)
		{
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONFIG_REG, 5),
				Latte::REGADDR::SQ_ESGS_RING_BASE - LATTE_REG_BASE_CONFIG,
				0, 0xFFFFFF, 0, 0xFFFFFF);
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::SQ_ESGS_RING_ITEMSIZE - LATTE_REG_BASE_CONTEXT,
				0);
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::SQ_GSVS_RING_ITEMSIZE - LATTE_REG_BASE_CONTEXT,
				1);
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_CONTEXT_REG, 2),
				Latte::REGADDR::VGT_STRMOUT_EN - LATTE_REG_BASE_CONTEXT,
				0);
		}
		else if (setThreadGrouping)
		{
			gx2WriteGather_submit(pm4HeaderType3(IT_SET_ALL_CONTEXTS, 2),
				Latte::REGADDR::SPI_THREAD_GROUPING - LATTE_REG_BASE_CONTEXT,
				1);
		}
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
