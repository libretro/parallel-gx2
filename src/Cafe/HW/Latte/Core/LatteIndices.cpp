#include "Cafe/HW/Latte/Core/LatteConst.h"
#include "Cafe/HW/Latte/Renderer/Renderer.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/Core/LattePerformanceMonitor.h"
#include "Common/cpu_features.h"
#include "Cafe/HW/Latte/Core/latte_indices.h"

static_assert((uint32)LatteIndexType::U16_LE == LIDX_U16_LE && (uint32)LatteIndexType::U32_LE == LIDX_U32_LE);
static_assert((uint32)LatteIndexType::U16_BE == LIDX_U16_BE && (uint32)LatteIndexType::U32_BE == LIDX_U32_BE && (uint32)LatteIndexType::AUTO == LIDX_AUTO);
static_assert((uint32)LattePrimitiveMode::TRIANGLE_FAN == LIDX_TRIANGLE_FAN && (uint32)LattePrimitiveMode::LINE_LOOP == LIDX_LINE_LOOP);
static_assert((uint32)LattePrimitiveMode::QUADS == LIDX_QUADS && (uint32)LattePrimitiveMode::QUAD_STRIP == LIDX_QUAD_STRIP);

struct
{
	struct CacheEntry
	{
		// input data
		const void* lastPtr;
		uint32 lastCount;
		LattePrimitiveMode lastPrimitiveMode;
		LatteIndexType lastIndexType;
		uint64 lastUsed;
		// output
		uint32 indexMax;
		Renderer::INDEX_TYPE renderIndexType;
		uint32 outputCount;
		Renderer::IndexAllocation indexAllocation;
	};
	std::array<CacheEntry, 8> entry;
	uint64 currentUsageCounter{0};
}LatteIndexCache{};

void LatteIndices_invalidate(const void* memPtr, uint32 size)
{
	for(auto& entry : LatteIndexCache.entry)
	{
		if (entry.lastPtr >= memPtr && (entry.lastPtr < ((uint8*)memPtr + size)) )
		{
			if(entry.lastPtr != nullptr)
				g_renderer->indexData_releaseIndexMemory(entry.indexAllocation);
			entry.lastPtr = nullptr;
			entry.lastCount = 0;
		}
	}
}

void LatteIndices_invalidateAll()
{
	for(auto& entry : LatteIndexCache.entry)
	{
		if (entry.lastPtr != nullptr)
			g_renderer->indexData_releaseIndexMemory(entry.indexAllocation);
		entry.lastPtr = nullptr;
		entry.lastCount = 0;
	}
}

uint64 LatteIndices_GetNextUsageIndex()
{
	return LatteIndexCache.currentUsageCounter++;
}

// the host's API draws no fans
static bool _fanAsStrip()
{
	return g_renderer->GetType() == RendererAPI::Metal || RendererAPI_IsDirect3D(g_renderer->GetType());
}

static int _simd()
{
#if defined(ARCH_X86_64)
	if (g_CPUFeatures.x86.avx2)
		return LIDX_SIMD_AVX2;
	if (g_CPUFeatures.x86.sse4_1 && g_CPUFeatures.x86.ssse3)
		return LIDX_SIMD_SSE41;
#endif
	return LIDX_SIMD_NONE;
}

void LatteIndices_decode(const void* indexData, LatteIndexType indexType, uint32 count, LattePrimitiveMode primitiveMode, uint32& indexMax, Renderer::INDEX_TYPE& renderIndexType, uint32& outputCount, Renderer::IndexAllocation& indexAllocation)
{
	// what this should do:
	// [x] use fast SIMD-based index decoding
	// [x] unpack QUAD indices to triangle indices
	// [x] calculate min and max index, be careful about primitive restart index
	// [x] decode data directly into coherent memory buffer?
	// [ ] better cache implementation, allow to cache across frames

	// reuse from cache if data didn't change
	auto cacheEntry = std::find_if(LatteIndexCache.entry.begin(), LatteIndexCache.entry.end(), [indexData, count, primitiveMode, indexType](const auto& entry)
	{
		return entry.lastPtr == indexData && entry.lastCount == count && entry.lastPrimitiveMode == primitiveMode && entry.lastIndexType == indexType;
	});
	if (cacheEntry != LatteIndexCache.entry.end())
	{
		indexMax = cacheEntry->indexMax;
		renderIndexType = cacheEntry->renderIndexType;
		outputCount = cacheEntry->outputCount;
		indexAllocation = cacheEntry->indexAllocation;
		cacheEntry->lastUsed = LatteIndices_GetNextUsageIndex();
		return;
	}

	uint32 primitiveRestartIndex = LatteGPUState.contextNew.VGT_MULTI_PRIM_IB_RESET_INDX.get_RESTART_INDEX();

	// the size and the indices in latte_indices.c
	const bool fanAsStrip = _fanAsStrip();
	const uint64 indexOutputSize64 = lidx_output_size((uint32)primitiveMode, (uint32)indexType, count, fanAsStrip);
	if (indexOutputSize64 == 0)
	{
		outputCount = count;
		indexMax = std::max(count, 1u)-1;
		renderIndexType = Renderer::INDEX_TYPE::NONE;
		indexAllocation = {};
		return; // no indices
	}
	// more than 32 bits hold: nothing drawn (the size wrapped round to a
	// small buffer the indices were written past)
	if (indexOutputSize64 > 0xFFFFFFFFull)
	{
		cemuLog_logOnce(LogType::Force, "LatteIndices: {} indices are too many to draw", count);
		outputCount = 0;
		indexMax = 0;
		renderIndexType = Renderer::INDEX_TYPE::NONE;
		indexAllocation = {};
		return;
	}
	const uint32 indexOutputSize = (uint32)indexOutputSize64;
	// query index buffer from renderer
	indexAllocation = g_renderer->indexData_reserveIndexMemory(indexOutputSize);
	void* indexOutputPtr = indexAllocation.mem;

	lidx_result_t decoded;
	lidx_decode(indexData, (uint32)indexType, count, (uint32)primitiveMode, fanAsStrip, primitiveRestartIndex, _simd(), indexOutputPtr, &decoded);
	indexMax = decoded.index_max;
	outputCount = decoded.out_count;
	renderIndexType = decoded.out_size == 4 ? Renderer::INDEX_TYPE::U32 : (decoded.out_size == 2 ? Renderer::INDEX_TYPE::U16 : Renderer::INDEX_TYPE::NONE);
	g_renderer->indexData_uploadIndexMemory(indexAllocation);
	performanceMonitor.cycle[performanceMonitor.cycleIndex].indexDataUploaded += indexOutputSize;
	// get least recently used cache entry
	auto lruEntry = std::min_element(LatteIndexCache.entry.begin(), LatteIndexCache.entry.end(), [](const auto& a, const auto& b)
	{
		return a.lastUsed < b.lastUsed;
	});
	// invalidate previous allocation
	if(lruEntry->lastPtr != nullptr)
		g_renderer->indexData_releaseIndexMemory(lruEntry->indexAllocation);
	// update cache
	lruEntry->lastPtr = indexData;
	lruEntry->lastCount = count;
	lruEntry->lastPrimitiveMode = primitiveMode;
	lruEntry->lastIndexType = indexType;
	lruEntry->indexMax = indexMax;
	lruEntry->renderIndexType = renderIndexType;
	lruEntry->outputCount = outputCount;
	lruEntry->indexAllocation = indexAllocation;
	lruEntry->lastUsed = LatteIndices_GetNextUsageIndex();
}
