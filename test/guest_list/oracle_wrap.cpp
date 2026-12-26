// The old heap table and lists (oracle_list.inc, from coreinit_MEM.cpp) in
// namespace oracle over the core's precompiled header, with the heap base
// and asserts stood in for, and flat calls into them by guest address for
// list_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

namespace oracle
{
	inline void cemu_assert(bool) {}
	inline void cemu_assert_debug(bool) {}

	struct MEMLink
	{
		MEMPTR<void> prev;
		MEMPTR<void> next;
	};

	struct MEMList
	{
		MEMPTR<void> head;
		MEMPTR<void> tail;
		uint16be numObjects;
		uint16be offset;
	};

	struct MEMHeapBase
	{
		/* +0x00 */ uint32be magic;
		/* +0x04 */ MEMLink link;
		/* +0x0C */ MEMList childList;
		/* +0x18 */ MEMPTR<void> heapStart;
		/* +0x1C */ MEMPTR<void> heapEnd;
	};
	typedef MEMHeapBase* MEMHeapHandle;

	void* MEMGetFirstListObject(MEMList* list);
	void* MEMGetNextListObject(MEMList* list, void* object);

#include "oracle_list.inc"
}

static void* P(uint32_t a) { return MEMPTR<void>(a).GetPtr(); }
static uint32_t G(const void* p) { return MEMPTR<void>((void*)p).GetMPTR(); }
static oracle::MEMList* L(uint32_t a) { return (oracle::MEMList*)(memory_base + a); }

void oracle_list_init(uint32_t list, uint32_t offset) { oracle::MEMInitList(L(list), offset); }
void oracle_list_append(uint32_t list, uint32_t obj) { oracle::MEMAppendListObject(L(list), P(obj)); }
void oracle_list_prepend(uint32_t list, uint32_t obj) { oracle::MEMPrependListObject(L(list), P(obj)); }
void oracle_list_remove(uint32_t list, uint32_t obj) { oracle::MEMRemoveListObject(L(list), P(obj)); }
uint32_t oracle_list_next(uint32_t list, uint32_t obj) { return G(oracle::MEMGetNextListObject(L(list), P(obj))); }
uint32_t oracle_list_prev(uint32_t list, uint32_t obj) { return G(oracle::MEMGetPrevListObject(L(list), P(obj))); }
uint32_t oracle_list_nth(uint32_t list, uint32_t index) { return G(oracle::MEMGetNthListObject(L(list), index)); }
bool oracle_list_contains(uint32_t list, uint32_t obj) { return oracle::MEMList_ContainsHeap(L(list), (oracle::MEMHeapBase*)P(obj)); }
uint32_t oracle_heap_containing(uint32_t list, uint32_t addr) { return G(oracle::_MEMList_FindContainingHeap(L(list), (oracle::MEMHeapBase*)P(addr))); }

bool oracle_table_add(uint32_t heap) { return oracle::MEMHeapTable_Add((oracle::MEMHeapBase*)P(heap)); }
bool oracle_table_remove(uint32_t heap) { return oracle::MEMHeapTable_Remove((oracle::MEMHeapBase*)P(heap)); }
unsigned oracle_table(uint32_t* heaps)
{
	for (int i = 0; i < MEM_MAX_HEAP_TABLE; i++)
		heaps[i] = G(oracle::g_heapTable[i]);
	return (unsigned)oracle::g_heapTableCount;
}
