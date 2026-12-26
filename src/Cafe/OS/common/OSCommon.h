#pragma once

#include <string_view>

struct PPCInterpreter_t;

#define OSLIB_FUNCTIONTABLE_TYPE_FUNCTION	(1)
#define OSLIB_FUNCTIONTABLE_TYPE_POINTER	(2)

void osLib_generateHashFromName(const char* name, uint32* hashA, uint32* hashB);
sint32 osLib_getFunctionIndex(const char* libraryName, const char* functionName);
std::string_view osLib_getFunctionNameByIndex(sint32 hleFuncIndex);
uint32 osLib_getPointer(const char* libraryName, const char* functionName);

void osLib_addFunctionInternal(const char* libraryName, const char* functionName, void(*osFunction)(PPCInterpreter_t* hCPU));
#define osLib_addFunction(__p1, __p2, __p3) osLib_addFunctionInternal((const char*)__p1, __p2, __p3)
void osLib_addVirtualPointer(const char* libraryName, const char* functionName, uint32 vPtr);

void osLib_returnFromFunction(PPCInterpreter_t* hCPU, uint32 returnValue);
void osLib_returnFromFunction64(PPCInterpreter_t* hCPU, uint64 returnValue64);

// libs
#include "Cafe/OS/libs/coreinit/coreinit.h"

// from coreinit but more convenient to have this in the common header
namespace coreinit
{
	enum class RplEntryReason
	{
		Loaded = 1,
		Unloaded = 2,
	};
}

// utility functions
#include "Cafe/OS/common/OSUtil.h"

// va_list
struct ppc_va_list
{
	uint8be gprIndex;
	uint8be fprIndex;
	uint8be _padding2[2];
	MEMPTR<uint8be> overflow_arg_area;
	MEMPTR<uint8be> reg_save_area;
};
static_assert(sizeof(ppc_va_list) == 0xC);

struct ppc_va_list_reg_storage
{
	uint32be gpr_save_area[8]; // 32 bytes, r3 to r10
	float64be fpr_save_area[8]; // 64 bytes, f1 to f8
	ppc_va_list vargs;
	uint32be padding;
};
static_assert(sizeof(ppc_va_list_reg_storage) == 0x70);

// Equivalent of va_start for PPC HLE functions. Must be called before any StackAllocator<> definitions
#define ppc_define_va_list(__gprIndex, __fprIndex) \
	MPTR vaOriginalR1 = PPCInterpreter_getCurrentInstance()->gpr[1]; \
	StackAllocator<ppc_va_list_reg_storage> va_list_storage; \
	for(int i=3; i<=10; i++) va_list_storage->gpr_save_area[i-3] = PPCInterpreter_getCurrentInstance()->gpr[i]; \
	for(int i=1; i<=8; i++) va_list_storage->fpr_save_area[i-1] = PPCInterpreter_getCurrentInstance()->fpr[i].fp0; \
	va_list_storage->vargs.gprIndex = __gprIndex; \
	va_list_storage->vargs.fprIndex = __fprIndex; \
	va_list_storage->vargs.reg_save_area = (uint8be*)&va_list_storage; \
	va_list_storage->vargs.overflow_arg_area = {vaOriginalR1 + 8}; \
	ppc_va_list& vargs = va_list_storage->vargs;
