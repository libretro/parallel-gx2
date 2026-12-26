	struct OSCoroutine
	{
		/* +0x00 */ uint32 lr;
		/* +0x04 */ uint32 cr;
		/* +0x08 */ uint32 gqr1;
		/* +0x0C */ uint32 r1;  // stack pointer
		/* +0x10 */ uint32 r2;
		/* +0x14 */ uint32 r13;
		/* +0x18 */ uint32 gpr[18];
		uint64 fpr[18];
		uint64 psr[18];
	};

	static_assert(sizeof(OSCoroutine) == 0x180);

	void coreinitExport_OSInitCoroutine(PPCInterpreter_t* hCPU)
	{
		OSCoroutine* coroutine = (OSCoroutine*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
		coroutine->lr = _swapEndianU32(hCPU->gpr[4]);
		coroutine->r1 = _swapEndianU32(hCPU->gpr[5]);
		osLib_returnFromFunction(hCPU, 0);
	}

	void coreinitCoroutine_OSSaveCoroutine(OSCoroutine* coroutine, PPCInterpreter_t* hCPU)
	{
		coroutine->lr = _swapEndianU32(hCPU->spr.LR);
		coroutine->cr = _swapEndianU32(ppc_getCR(hCPU));
		coroutine->gqr1 = _swapEndianU32(hCPU->spr.UGQR[1]);
		coroutine->r1 = _swapEndianU32(hCPU->gpr[1]);
		coroutine->r2 = _swapEndianU32(hCPU->gpr[2]);
		coroutine->r13 = _swapEndianU32(hCPU->gpr[13]);
		for (sint32 i = 14; i < 32; i++)
			coroutine->gpr[i - 14] = _swapEndianU32(hCPU->gpr[i]);
		for (sint32 i = 14; i < 32; i++)
		{
			coroutine->fpr[i - 14] = _swapEndianU64(hCPU->fpr[i].fp0int);
		}
		for (sint32 i = 14; i < 32; i++)
		{
			coroutine->psr[i - 14] = _swapEndianU64(hCPU->fpr[i].fp1int);
		}
	}

	void coreinitCoroutine_OSLoadCoroutine(OSCoroutine* coroutine, PPCInterpreter_t* hCPU)
	{
		hCPU->spr.LR = _swapEndianU32(coroutine->lr);
		ppc_setCR(hCPU, _swapEndianU32(coroutine->cr));
		hCPU->spr.UGQR[1] = _swapEndianU32(coroutine->gqr1);
		hCPU->gpr[1] = _swapEndianU32(coroutine->r1);
		hCPU->gpr[2] = _swapEndianU32(coroutine->r2);
		hCPU->gpr[13] = _swapEndianU32(coroutine->r13);
		for (sint32 i = 14; i < 32; i++)
			hCPU->gpr[i] = _swapEndianU32(coroutine->gpr[i - 14]);
		for (sint32 i = 14; i < 32; i++)
		{
			hCPU->fpr[i].fp0int = _swapEndianU64(coroutine->fpr[i - 14]);
		}
		for (sint32 i = 14; i < 32; i++)
		{
			hCPU->fpr[i].fp1int = _swapEndianU64(coroutine->psr[i - 14]);
		}
	}
