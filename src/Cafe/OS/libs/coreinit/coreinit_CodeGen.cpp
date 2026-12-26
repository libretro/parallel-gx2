#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/RPL/rpl.h"
#include "Cafe/OS/libs/coreinit/coreinit_CodeGen.h"
#include "Cafe/HW/Espresso/Recompiler/PPCRecompiler.h"
#include "Common/ExceptionHandler/ExceptionHandler.h"
#include "codegen_area.h"

namespace coreinit
{
	// the area's range and its copy of what it held (static: its pages are
	// only the host's once touched), in codegen_area.c
	static constexpr uint32 CODEGEN_SIZE = 0x01000000; // todo: Read from cos.xml
	static uint8 s_codeGenShadow[CODEGEN_SIZE];
	static codegen_area_t s_codeGen;

	static void _invalidateLine(void*, uint32 ea)
	{
		PPCRecompiler_invalidateRange(ea, ea + CG_LINE);
	}

	void OSGetCodegenVirtAddrRange(betype<uint32>* rangeStart, betype<uint32>* rangeSize)
	{
		uint32 start, size;
		// on first call, allocate range
		if (!cg_range(&s_codeGen, &start, &size))
		{
			cg_open(&s_codeGen, RPLLoader_AllocateCodeSpace(CODEGEN_SIZE, 0x1000), CODEGEN_SIZE);
			cg_range(&s_codeGen, &start, &size);
		}
		*rangeStart = start;
		*rangeSize = size;
	}

	void OSGetCodegenVirtAddrRangeInternal(uint32& rangeStart, uint32& rangeSize)
	{
		cg_range(&s_codeGen, &rangeStart, &rangeSize);
	}

	void ICInvalidateRange(uint32 startAddress, uint32 size)
	{
		cg_invalidate(&s_codeGen, memory_base, startAddress, size, _invalidateLine, nullptr);
	}

	void coreinitExport_OSCodegenCopy(PPCInterpreter_t* hCPU)
	{
		const uint32 codeAddrDest = hCPU->gpr[3];
		const uint32 memAddrSrc = hCPU->gpr[4];
		const uint32 size = hCPU->gpr[5];
		// into the area, from guest memory
		if (!cg_holds(&s_codeGen, codeAddrDest, size) || (uint64)memAddrSrc + size > 0x100000000ull)
		{
			cemuLog_log(LogType::APIErrors, "OSCodegenCopy(0x{:08x}, 0x{:08x}, 0x{:x}): not within the code generation area", codeAddrDest, memAddrSrc, size);
			osLib_returnFromFunction(hCPU, 0);
			return;
		}
		memmove(memory_getPointerFromVirtualOffset(codeAddrDest), memory_getPointerFromVirtualOffset(memAddrSrc), size);
		// invalidate recompiler range
		cg_invalidate(&s_codeGen, memory_base, codeAddrDest, size, _invalidateLine, nullptr);
		osLib_returnFromFunction(hCPU, 0);
	}

	void codeGenHandleICBI(uint32 ea)
	{
		cg_icbi(&s_codeGen, memory_base, ea, _invalidateLine, nullptr);
	}

	bool _avoidCodeGenJIT = false;

	// currently we dont handle code invalidation well for direct write access
	// therefore if we detect attempts to write we will disable JITing the area
	bool codeGenShouldAvoid()
	{
		return _avoidCodeGenJIT;
	}

	bool OSSwitchSecCodeGenMode(bool isRXOnly)
	{
		if (!_avoidCodeGenJIT)
		{
			cemuLog_log(LogType::Force, "Disable JIT on dynamic code area");
		}
		_avoidCodeGenJIT = true; // this function getting called is usually a sign that 
		// does this have a return value?
		return true;
	}

	void InitializeCodeGen()
	{
		// a title's area is its own: given out again on its first call
		cg_init(&s_codeGen, s_codeGenShadow, CODEGEN_SIZE);
		_avoidCodeGenJIT = false;

		cafeExportRegister("coreinit", OSGetCodegenVirtAddrRange, LogType::Placeholder);
		cafeExportRegister("coreinit", ICInvalidateRange, LogType::Placeholder);

		osLib_addFunction("coreinit", "OSCodegenCopy", coreinitExport_OSCodegenCopy);

		cafeExportRegister("coreinit", OSSwitchSecCodeGenMode, LogType::Placeholder);
	}
}
