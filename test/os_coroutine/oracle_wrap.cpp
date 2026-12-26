// The old coroutine save, load and init (oracle_coroutine.inc, from
// coreinit_Coroutine.cpp and .h) in namespace oracle over the core's
// precompiled header, with the CPU's state stood in for, and flat calls
// into them for coroutine_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		struct FPR_t
		{
			uint64 fp0int;
			uint64 fp1int;
		};
		struct PPCInterpreter_t
		{
			uint32 gpr[32];
			FPR_t fpr[32];
			struct
			{
				uint32 LR;
				uint32 UGQR[8];
			} spr;
			uint32 cr;
		};
		inline uint32 ppc_getCR(PPCInterpreter_t* hCPU) { return hCPU->cr; }
		inline void ppc_setCR(PPCInterpreter_t* hCPU, uint32 v) { hCPU->cr = v; }
		inline void osLib_returnFromFunction(PPCInterpreter_t* hCPU, uint32 r) { hCPU->gpr[3] = r; }
		inline uint8* memory_getPointerFromVirtualOffset(uint32 a) { return memory_base + a; }
#include "oracle_coroutine.inc"
	}
}

using oracle::coreinit::OSCoroutine;
typedef oracle::coreinit::PPCInterpreter_t CPU;
using oracle::coreinit::coreinitCoroutine_OSSaveCoroutine;
using oracle::coreinit::coreinitCoroutine_OSLoadCoroutine;
using oracle::coreinit::coreinitExport_OSInitCoroutine;

static void to_cpu(CPU* h, const oracle_regs_t* r)
{
	memcpy(h->gpr, r->gpr, sizeof(h->gpr));
	memcpy(h->fpr, r->fpr, sizeof(h->fpr));
	h->spr.LR = r->lr;
	h->spr.UGQR[1] = r->gqr1;
	h->cr = r->cr;
}

static void from_cpu(oracle_regs_t* r, const CPU* h)
{
	memcpy(r->gpr, h->gpr, sizeof(h->gpr));
	memcpy(r->fpr, h->fpr, sizeof(h->fpr));
	r->lr = h->spr.LR;
	r->gqr1 = h->spr.UGQR[1];
	r->cr = h->cr;
}

void oracle_set_base(uint8_t* base) { memory_base = base; }

void oracle_save(uint32_t co, const oracle_regs_t* r)
{
	CPU h;
	to_cpu(&h, r);
	coreinitCoroutine_OSSaveCoroutine((OSCoroutine*)(memory_base + co), &h);
}

void oracle_load(uint32_t co, oracle_regs_t* r)
{
	CPU h;
	to_cpu(&h, r);
	coreinitCoroutine_OSLoadCoroutine((OSCoroutine*)(memory_base + co), &h);
	from_cpu(r, &h);
}

void oracle_init(uint32_t co, uint32_t lr, uint32_t sp)
{
	CPU h = {};
	h.gpr[3] = co;
	h.gpr[4] = lr;
	h.gpr[5] = sp;
	coreinitExport_OSInitCoroutine(&h);
}
