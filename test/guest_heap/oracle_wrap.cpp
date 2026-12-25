// The old expanded, frame, unit and block heaps (oracle_*.h, oracle_*.cpp) in
// namespace oracle over the core's precompiled header, with the heap base,
// heap table, lock, fill values, visitor callback, asserts and logging stood
// in for, and flat calls into them for heap_test.cpp. The block heap's
// lock is the scheduler's there, stood in for as well.
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

static uint32_t s_fill[3];
static uint32_t* s_visit;
static unsigned s_visit_n, s_visit_max;

void oracle_base_init(uint8_t* base, uint32_t heap, uint32_t magic, uint32_t start, uint32_t end, uint32_t flags)
{
	uint8_t* h = base + heap;
	memset(h, 0, 0x34);
	h[0] = (uint8_t)(magic >> 24); h[1] = (uint8_t)(magic >> 16); h[2] = (uint8_t)(magic >> 8); h[3] = (uint8_t)magic;
	h[0x18] = (uint8_t)(start >> 24); h[0x19] = (uint8_t)(start >> 16); h[0x1A] = (uint8_t)(start >> 8); h[0x1B] = (uint8_t)start;
	h[0x1C] = (uint8_t)(end >> 24); h[0x1D] = (uint8_t)(end >> 16); h[0x1E] = (uint8_t)(end >> 8); h[0x1F] = (uint8_t)end;
	h[0x33] = (uint8_t)flags;
}

void oracle_set_fill(uint32_t on_alloc, uint32_t on_free)
{
	s_fill[1] = on_alloc;
	s_fill[2] = on_free;
}

#undef assert_dbg
#define assert_dbg() do {} while (0)

namespace oracle
{
	struct MEMLink_t
	{
		MPTR prevObject;
		MPTR nextObject;
	};

	struct MEMList_t
	{
		MPTR headObject;
		MPTR tailObject;
		uint16 numObjects;
		uint16 offset;
	};

	inline uint8* memory_getPointerFromVirtualOffset(uint32 a) { return memory_base + a; }
	inline uint8* memory_getPointerFromVirtualOffsetAllowNull(uint32 a) { return a ? memory_base + a : nullptr; }
	inline uint32 memory_getVirtualOffsetFromPointer(void* p) { return p ? (uint32)((uint8*)p - memory_base) : 0; }
	inline void __OSLockScheduler() {}
	inline void __OSUnlockScheduler() {}

	inline void cemu_assert(bool) {}
	inline void cemu_assert_debug(bool) {}
	inline void cemu_assert_suspicious() {}
	inline void cemu_assert_unimplemented() {}
	template<typename... T>
	bool cemuLog_log(T&&...)
	{
		return false;
	}
	template<typename... T>
	bool cemuLog_logDebug(T&&...)
	{
		return false;
	}

	namespace coreinit
	{
#define MEM_HEAP_INVALID_HANDLE (nullptr)
#define MEM_HEAP_DEFAULT_ALIGNMENT 4
#define MIN_ALIGNMENT 4
#define MIN_ALIGNMENT_MINUS_ONE (MIN_ALIGNMENT-1)
#define MEM_HEAP_OPTION_NONE		(0)
#define MEM_HEAP_OPTION_CLEAR		(1 << 0)
#define MEM_HEAP_OPTION_FILL		(1 << 1)
#define MEM_HEAP_OPTION_THREADSAFE	(1 << 2)

		enum class MEMHeapMagic : uint32
		{
			UNIT_HEAP = 'UNTH',
			BLOCK_HEAP = 'BLKH',
			FRAME_HEAP = 'FRMH',
			EXP_HEAP = 'EXPH',
			USER_HEAP = 'USRH',
		};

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

		struct OSSpinLock
		{
			uint32be v[4];
		};

		struct MEMHeapBase
		{
			/* +0x00 */ betype<MEMHeapMagic> magic;
			/* +0x04 */ MEMLink link;
			/* +0x0C */ MEMList childList;
			/* +0x18 */ MEMPTR<void> heapStart;
			/* +0x1C */ MEMPTR<void> heapEnd;
			/* +0x20 */ OSSpinLock spinlock;
			/* +0x30 */ uint8 _ukn[3];
			/* +0x33 */ uint8 flags;

			void AcquireLock() {}
			void ReleaseLock() {}
			bool HasOptionClear() const { return (flags & MEM_HEAP_OPTION_CLEAR) != 0; }
			bool HasOptionFill() const { return (flags & MEM_HEAP_OPTION_FILL) != 0; }
		};
		static_assert(sizeof(MEMHeapBase) == 0x34);
		typedef MEMHeapBase* MEMHeapHandle;

		enum class HEAP_FILL_TYPE : uint32
		{
			ON_HEAP_CREATE = 0,
			ON_ALLOC = 1,
			ON_FREE = 2,
		};

		inline void OSUninterruptibleSpinLock_Acquire(OSSpinLock*) {}
		inline void OSUninterruptibleSpinLock_Release(OSSpinLock*) {}

		inline uint32 MEMGetFillValForHeap(HEAP_FILL_TYPE type)
		{
			return s_fill[(uint32)type];
		}

		inline void MEMInitHeapBase(MEMHeapBase* heap, MEMHeapMagic magic, void* heapStart, void* heapEnd, uint32 createFlags)
		{
			oracle_base_init(memory_base, MEMPTR<void>(heap).GetMPTR(), (uint32)magic, MEMPTR<void>(heapStart).GetMPTR(),
				MEMPTR<void>(heapEnd).GetMPTR(), createFlags);
		}
		inline void MEMBaseDestroyHeap(MEMHeapBase*) {}
		inline bool MEMHeapTable_Add(MEMHeapBase*) { return true; }
		inline bool MEMHeapTable_Remove(MEMHeapBase*) { return true; }

		inline void PPCCoreCallback(MPTR, MPTR mem, MPTR, uint32)
		{
			if (s_visit_n < s_visit_max)
				s_visit[s_visit_n] = mem;
			s_visit_n++;
		}

	}

#include "oracle_exp.h"
#include "oracle_frm.h"
#include "oracle_unit.h"
#include "oracle_block.h"
}

ENABLE_BITMASK_OPERATORS(oracle::coreinit::FrmHeapMode);

namespace oracle
{
#include "oracle_exp.cpp"
#include "oracle_frm.cpp"
#include "oracle_unit.cpp"
#include "oracle_block.cpp"
}

using namespace oracle::coreinit;

static void* P(uint32_t a)
{
	return MEMPTR<void>(a).GetPtr();
}

static uint32_t G(const void* p)
{
	return MEMPTR<void>((void*)p).GetMPTR();
}

uint32_t oracle_exp_create(uint32_t start, uint32_t size, uint32_t flags) { return G(MEMCreateExpHeapEx(P(start), size, flags)); }
uint32_t oracle_exp_alloc(uint32_t heap, uint32_t size, int32_t alignment) { return G(MEMAllocFromExpHeapEx((MEMHeapHandle)P(heap), size, alignment)); }
void oracle_exp_free(uint32_t heap, uint32_t mem) { MEMFreeToExpHeap((MEMHeapHandle)P(heap), P(mem)); }
uint32_t oracle_exp_resize(uint32_t heap, uint32_t mem, uint32_t size) { return MEMResizeForMBlockExpHeap((MEMHeapHandle)P(heap), P(mem), size); }
uint32_t oracle_exp_adjust(uint32_t heap) { return MEMAdjustExpHeap((MEMHeapHandle)P(heap)); }
uint32_t oracle_exp_total_free(uint32_t heap) { return MEMGetTotalFreeSizeForExpHeap((MEMHeapHandle)P(heap)); }
uint32_t oracle_exp_allocatable(uint32_t heap, int32_t alignment) { return MEMGetAllocatableSizeForExpHeapEx((MEMHeapHandle)P(heap), alignment); }
uint16_t oracle_exp_set_mode(uint32_t heap, uint16_t mode) { return MEMSetAllocModeForExpHeap((MEMHeapHandle)P(heap), mode); }
uint16_t oracle_exp_get_mode(uint32_t heap) { return MEMGetAllocModeForExpHeap((MEMHeapHandle)P(heap)); }
uint16_t oracle_exp_set_group(uint32_t heap, uint16_t group) { return MEMSetGroupIDForExpHeap((MEMHeapHandle)P(heap), group); }
uint16_t oracle_exp_get_group(uint32_t heap) { return MEMGetGroupIDForExpHeap((MEMHeapHandle)P(heap)); }
unsigned oracle_exp_visit(uint32_t heap, uint32_t* mems, unsigned max)
{
	s_visit = mems;
	s_visit_n = 0;
	s_visit_max = max;
	MEMVisitAllocatedForExpHeap((MEMHeapHandle)P(heap), MEMPTR<void>(0x100u), 7);
	return s_visit_n;
}
uint32_t oracle_exp_block_size(uint32_t mem) { return MEMGetSizeForMBlockExpHeap(P(mem)); }
uint16_t oracle_exp_block_group(uint32_t mem) { return MEMGetGroupIDForMBlockExpHeap(P(mem)); }
uint16_t oracle_exp_block_dir(uint32_t mem) { return MEMGetAllocDirForMBlockExpHeap(P(mem)); }

uint32_t oracle_frm_create(uint32_t start, uint32_t size, uint32_t flags) { return G(MEMCreateFrmHeapEx(P(start), size, flags)); }
uint32_t oracle_frm_allocatable(uint32_t heap, int32_t alignment) { return MEMGetAllocatableSizeForFrmHeapEx((MEMFrmHeap*)P(heap), alignment); }
uint32_t oracle_frm_alloc(uint32_t heap, uint32_t size, int32_t alignment) { return G(MEMAllocFromFrmHeapEx((MEMFrmHeap*)P(heap), size, alignment)); }
void oracle_frm_free(uint32_t heap, uint32_t mode) { MEMFreeToFrmHeap((MEMFrmHeap*)P(heap), (FrmHeapMode)mode); }
bool oracle_frm_record(uint32_t heap, uint32_t id) { return MEMRecordStateForFrmHeap((MEMFrmHeap*)P(heap), id); }
bool oracle_frm_free_by_state(uint32_t heap, uint32_t id) { return MEMFreeByStateToFrmHeap((MEMFrmHeap*)P(heap), id); }
uint32_t oracle_frm_free_start(uint32_t heap) { return G(MEMiGetFreeStartForFrmHeap((MEMFrmHeap*)P(heap))); }
uint32_t oracle_frm_free_end(uint32_t heap) { return G(MEMiGetFreeEndForFrmHeap((MEMFrmHeap*)P(heap))); }

uint32_t oracle_unit_create(uint32_t start, uint32_t heap_size, uint32_t block_size, uint32_t alignment, uint32_t flags) { return G(MEMCreateUnitHeapEx(P(start), heap_size, block_size, alignment, flags)); }
uint32_t oracle_unit_calc_size(uint32_t block_size, uint32_t count, uint32_t alignment) { return MEMCalcHeapSizeForUnitHeap(block_size, count, alignment); }
uint32_t oracle_unit_count_free(uint32_t heap) { return MEMCountFreeBlockForUnitHeap((MEMUnitHeap*)P(heap)); }
uint32_t oracle_unit_alloc(uint32_t heap) { return G(MEMAllocFromUnitHeap((MEMUnitHeap*)P(heap))); }
void oracle_unit_free(uint32_t heap, uint32_t mem) { MEMFreeToUnitHeap((MEMUnitHeap*)P(heap), P(mem)); }

uint32_t oracle_block_init(uint32_t header, uint32_t start, uint32_t end, uint32_t track_mem, uint32_t track_size, uint32_t flags)
{
	return G(MEMInitBlockHeap((MEMBlockHeap2_t*)P(header), P(start), P(end), P(track_mem), track_size, flags));
}
int32_t oracle_block_add_tracking(uint32_t heap, uint32_t mem, uint32_t size) { return MEMAddBlockHeapTracking(heap, mem, size); }
uint32_t oracle_block_tracking_left(uint32_t heap) { return MEMGetTrackingLeftInBlockHeap(heap); }
uint32_t oracle_block_alloc(uint32_t heap, uint32_t size, int32_t alignment) { return MEMAllocFromBlockHeapEx(heap, size, alignment); }
void oracle_block_free(uint32_t heap, uint32_t mem) { MEMFreeToBlockHeap(heap, mem); }
uint32_t oracle_block_total_free(uint32_t heap) { return MEMGetTotalFreeSizeForBlockHeap((MEMBlockHeapDEPR*)P(heap)); }
uint32_t oracle_block_allocatable(uint32_t heap, int32_t alignment) { return (uint32_t)MEMGetAllocatableSizeForBlockHeapEx((MEMBlockHeap2_t*)P(heap), alignment); }
