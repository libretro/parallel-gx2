#pragma once

#include "util/MemMapper/host_mem.h"

// Address space and its pages, over the C (host_mem.c)
namespace MemMapper
{
	enum class PAGE_PERMISSION : uint32
	{
		P_READ = HOST_MEM_READ,
		P_WRITE = HOST_MEM_WRITE,
		P_EXECUTE = HOST_MEM_EXEC,
		// combined
		P_NONE = 0,
		P_RW = (HOST_MEM_READ | HOST_MEM_WRITE),
		P_RWX = (HOST_MEM_READ | HOST_MEM_WRITE | HOST_MEM_EXEC)
	};
	DEFINE_ENUM_FLAG_OPERATORS(PAGE_PERMISSION);

	inline size_t GetPageSize() { return host_mem_page_size(); }

	inline void* ReserveMemory(void* baseAddr, size_t size, PAGE_PERMISSION permissionFlags)
	{
		return host_mem_reserve(baseAddr, size, (unsigned)permissionFlags);
	}
	inline void FreeReservation(void* baseAddr, size_t size) { host_mem_release(baseAddr, size); }

	inline void* AllocateMemory(void* baseAddr, size_t size, PAGE_PERMISSION permissionFlags, bool fromReservation = false)
	{
		return host_mem_commit(baseAddr, size, (unsigned)permissionFlags, fromReservation);
	}
	inline void FreeMemory(void* baseAddr, size_t size, bool fromReservation = false)
	{
		host_mem_decommit(baseAddr, size, fromReservation);
	}
};
