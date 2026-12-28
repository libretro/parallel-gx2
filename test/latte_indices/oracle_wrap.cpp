// The old index decoding (oracle_indices.inc, from LatteIndices.cpp: its
// converters, vector paths, output size and the decode past its cache) in
// namespace oracle over the core's precompiled header, the renderer, the
// GPU's restart index and the CPU's features stood in for, and a flat call
// into it for indices_test.cpp
#include "Common/precompiled.h"
// Common/cpu_features.h's, without its detection
#if defined(ARCH_X86_64) && defined(__GNUC__)
#define ATTRIBUTE_AVX2 __attribute__((target("avx2")))
#define ATTRIBUTE_SSE41 __attribute__((target("sse4.1")))
#else
#define ATTRIBUTE_AVX2
#define ATTRIBUTE_SSE41
#endif

#if defined(ARCH_X86_64) && defined(__GNUC__)
#include <immintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

#include "oracle.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

static uint32 s_restart;
static void* s_out;
static uint32 s_outSize;
static bool s_fan;
static int s_simd;

namespace oracle
{
	enum class LattePrimitiveMode { TRIANGLE_FAN = 5, TRIANGLES = 4, LINE_LOOP = 0x12, QUADS = 0x13, QUAD_STRIP = 0x14 };
	enum class LatteIndexType { U16_LE = 0, U32_LE = 1, U16_BE = 4, U32_BE = 9, AUTO = 0xFFFF };
	enum class RendererAPI { Metal, Vulkan };
	struct Renderer
	{
		enum class INDEX_TYPE { NONE, U16, U32 };
		RendererAPI GetType() const { return s_fan ? RendererAPI::Metal : RendererAPI::Vulkan; }
	};
	static Renderer s_renderer;
	static Renderer* g_renderer = &s_renderer;
	inline bool RendererAPI_IsDirect3D(RendererAPI) { return false; }
	struct { struct { bool avx2, sse4_1, ssse3; } x86; } g_CPUFeatures;
	inline void cemu_assert_debug(bool) {}
	inline void cemu_assert_suspicious() {}
#include "oracle_indices.inc"
}

uint32_t oracle_size(uint32_t prim, uint32_t type, uint32_t count, bool fan)
{
	s_fan = fan;
	return oracle::LatteIndices_calculateIndexOutputSize((oracle::LattePrimitiveMode)prim, (oracle::LatteIndexType)type, count);
}

bool oracle_decode(const void* in, uint32_t type, uint32_t count, uint32_t prim, bool fan, uint32_t restart, int simd, void* out, uint32_t* indexMax, uint32_t* outCount, uint32_t* outSize, uint32_t* bytes)
{
	s_fan = fan;
	s_restart = restart;
	s_out = out;
	s_outSize = 0;
	oracle::g_CPUFeatures.x86.avx2 = simd >= 2;
	oracle::g_CPUFeatures.x86.sse4_1 = oracle::g_CPUFeatures.x86.ssse3 = simd >= 1;
	uint32 mx = 0, oc = 0;
	oracle::Renderer::INDEX_TYPE rt = oracle::Renderer::INDEX_TYPE::NONE;
	oracle::oracle_decode_body(in, (oracle::LatteIndexType)type, count, (oracle::LattePrimitiveMode)prim, mx, rt, oc);
	*indexMax = mx;
	*outCount = oc;
	*outSize = rt == oracle::Renderer::INDEX_TYPE::U32 ? 4 : rt == oracle::Renderer::INDEX_TYPE::U16 ? 2 : 0;
	*bytes = s_outSize;
	return s_outSize != 0;
}
