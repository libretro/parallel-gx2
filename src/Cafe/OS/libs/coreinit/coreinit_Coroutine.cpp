#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_Coroutine.h"
#include "Cafe/HW/Espresso/PPCState.h"
#include "Cafe/HW/Espresso/Interpreter/PPCInterpreterInternal.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/OS/RPL/rpl.h"
#include "Cafe/OS/libs/coreinit/os_coroutine.h"

namespace coreinit
{
	static uint32 s_PPCAddrOSSwitchCoroutineAfterOSLoadCoroutine = 0;

	static_assert(sizeof(OSCoroutine) == OS_COROUTINE_SIZE);
	static_assert(sizeof(FPR_t) == 16 && offsetof(FPR_t, fp0int) == 0 && offsetof(FPR_t, fp1int) == 8);

	static uint64* _fprPairs(PPCInterpreter_t* hCPU)
	{
		return &hCPU->fpr[0].fp0int;
	}

	// a coroutine at 0 or past the guest's memory is not written
	void coreinitExport_OSInitCoroutine(PPCInterpreter_t* hCPU)
	{
		if (!os_coroutine_init(memory_base, hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5]))
			cemuLog_logOnce(LogType::APIErrors, "OSInitCoroutine: coroutine 0x{:08x} is not in guest memory", hCPU->gpr[3]);
		osLib_returnFromFunction(hCPU, 0);
	}

	void coreinitCoroutine_OSSaveCoroutine(MPTR coroutine, PPCInterpreter_t* hCPU)
	{
		os_coroutine_save(memory_base, coroutine, hCPU->spr.LR, ppc_getCR(hCPU), hCPU->spr.UGQR[1], hCPU->gpr, _fprPairs(hCPU));
	}

	void coreinitCoroutine_OSLoadCoroutine(MPTR coroutine, PPCInterpreter_t* hCPU)
	{
		uint32 cr;
		uint32 gqr1;
		os_coroutine_load(memory_base, coroutine, &hCPU->spr.LR, &cr, &gqr1, hCPU->gpr, _fprPairs(hCPU));
		ppc_setCR(hCPU, cr);
		hCPU->spr.UGQR[1] = gqr1;
	}

	void coreinitExport_OSSwitchCoroutine(PPCInterpreter_t* hCPU)
	{
		// OSSwitchCoroutine is a wrapper for OSSaveCoroutine + OSLoadCoroutine but it has side effects that we need to care about:
		// r31 is saved and restored via the stack in OSSwitchCoroutine
		// r4 is stored in the r31 field of coroutineCurrent. Injustice: Gods Among Us reads the r31 field and expects it to match coroutineCurrent (0x027183D4 @ EU v16)
		// either coroutine at 0 or past the guest's memory: no switch
		const MPTR coroutineCurrent = hCPU->gpr[3];
		const MPTR coroutineNext = hCPU->gpr[4];
		if (!os_coroutine_valid(coroutineCurrent) || !os_coroutine_valid(coroutineNext))
		{
			cemuLog_logOnce(LogType::APIErrors, "OSSwitchCoroutine: coroutine 0x{:08x} or 0x{:08x} is not in guest memory", coroutineCurrent, coroutineNext);
			osLib_returnFromFunction(hCPU, 0);
			return;
		}
		hCPU->gpr[1] -= 0x10;
		memory_writeU32(hCPU->gpr[1]+0xC, hCPU->gpr[31]);
		memory_writeU32(hCPU->gpr[1]+0x14, hCPU->spr.LR);
		hCPU->spr.LR = s_PPCAddrOSSwitchCoroutineAfterOSLoadCoroutine;
		hCPU->gpr[31] = hCPU->gpr[4];
		coreinitCoroutine_OSSaveCoroutine(coroutineCurrent, hCPU);
		hCPU->gpr[3] = hCPU->gpr[31];
		hCPU->gpr[4] = 1;
		coreinitCoroutine_OSLoadCoroutine(coroutineNext, hCPU);
		hCPU->instructionPointer = hCPU->spr.LR;
	}

	void coreinitExport_OSSwitchCoroutineAfterOSLoadCoroutine(PPCInterpreter_t* hCPU)
	{
		// resuming after OSSaveCoroutine
		hCPU->gpr[31] = memory_readU32(hCPU->gpr[1]+0xC);
		hCPU->spr.LR = memory_readU32(hCPU->gpr[1]+0x14);
		hCPU->gpr[1] += 0x10;
		hCPU->instructionPointer = hCPU->spr.LR;
	}

	void coreinitExport_OSSwitchFiberEx(PPCInterpreter_t* hCPU)
	{
		ppcDefineParamU32(param0, 0);
		ppcDefineParamU32(param1, 1);
		ppcDefineParamU32(param2, 2);
		ppcDefineParamU32(param3, 3);
		ppcDefineParamMPTR(newInstructionPointer, 4);
		ppcDefineParamMPTR(newStackPointer, 5);

		MPTR prevStackpointer = hCPU->gpr[1];
		hCPU->gpr[1] = newStackPointer;
		hCPU->gpr[3] = param0;
		hCPU->gpr[4] = param1;
		hCPU->gpr[5] = param2;
		hCPU->gpr[6] = param3;

		PPCCore_executeCallbackInternal(newInstructionPointer);
		uint32 returnValue = hCPU->gpr[3];

		hCPU->gpr[1] = prevStackpointer;

		osLib_returnFromFunction(hCPU, returnValue);
	}

	void InitializeCoroutine()
	{
		osLib_addFunction("coreinit", "OSInitCoroutine", coreinitExport_OSInitCoroutine);
		osLib_addFunction("coreinit", "OSSwitchCoroutine", coreinitExport_OSSwitchCoroutine);
		osLib_addFunction("coreinit", "OSSwitchFiberEx", coreinitExport_OSSwitchFiberEx);

		s_PPCAddrOSSwitchCoroutineAfterOSLoadCoroutine = RPLLoader_MakePPCCallable(coreinitExport_OSSwitchCoroutineAfterOSLoadCoroutine);
	}
}