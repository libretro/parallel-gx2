// OSDynLoad's old module name and notify record (oracle_dynload.h from
// coreinit_DynLoad.h, oracle_dynload.inc from coreinit_DynLoad.cpp) in
// namespace oracle over the core's precompiled header, a module stood in
// for by the fields the record reads, and flat calls into them for
// dynload_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		struct RPLModule
		{
			MEMPTR<void> regionMappingBase_text;
			MPTR regionMappingBase_data;
			MEMPTR<char> ppcName;
			uint32 regionSize_text;
			uint32 regionOrigAddr_text;
			uint32 regionSize_data;
			uint32 regionOrigAddr_data;
		};
#include "oracle_dynload.h"
#include "oracle_dynload.inc"
	}
}

void oracle_set_base(uint8_t* base) { memory_base = base; }

void oracle_name(const char* path, char* out) { oracle::coreinit::oracle_module_name(path, out); }

void oracle_record(uint8_t* out, uint32_t name, uint32_t text_mapped, uint32_t text_linked, uint32_t text_size, uint32_t data_mapped, uint32_t data_linked, uint32_t data_size)
{
	oracle::coreinit::RPLModule m;
	m.ppcName = MEMPTR<char>(name);
	m.regionMappingBase_text = MEMPTR<void>(text_mapped);
	m.regionOrigAddr_text = text_linked;
	m.regionSize_text = text_size;
	m.regionMappingBase_data = data_mapped;
	m.regionOrigAddr_data = data_linked;
	m.regionSize_data = data_size;
	oracle::coreinit::oracle_info((oracle::coreinit::OSDynLoad_NotifyData*)out, &m);
}
