// The old command buffer read ahead (oracle_scan_h.inc and oracle_scan.inc,
// from LattePM4Scan.h and LattePM4Scan.cpp) in namespace oracle over the
// core's precompiled header, and a flat call into it for scan_test.cpp
#include "Common/precompiled.h"
#include <atomic>
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/Core/LatteConst.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "oracle.h"

namespace oracle
{
#include "oracle_scan_h.inc"
#include "oracle_scan.inc"
}

struct Through
{
	oracle_map_t map;
	oracle_draw_t onDraw;
	void* ctx;
};

static const uint32be* MapThrough(void* ctx, uint32 phys, uint32 count)
{
	Through* t = (Through*)ctx;
	return (const uint32be*)t->map(t->ctx, phys, count);
}

static bool DrawThrough(void* ctx, uint32* regs)
{
	Through* t = (Through*)ctx;
	return t->onDraw(t->ctx, regs);
}

int oracle_scan(uint32_t* regs, oracle_map_t map, oracle_draw_t onDraw, void* ctx, uint32_t maxDepth,
	uint32_t* semaphoreWaits, uint32_t maxPackets, const uint32_t* words, uint32_t count, uint32_t* draws, uint32_t* called)
{
	Through t = {map, onDraw, ctx};
	oracle::LattePM4Scan scan{};
	scan.regs = regs;
	scan.map = MapThrough;
	scan.onDraw = DrawThrough;
	scan.ctx = &t;
	scan.maxDepth = maxDepth;
	scan.semaphoreWaits = *semaphoreWaits;
	scan.maxPackets = maxPackets;
	oracle::LattePM4_Scan(scan, (const uint32be*)words, count);
	*semaphoreWaits = scan.semaphoreWaits;
	*draws = scan.draws;
	*called = scan.called;
	return (int)scan.end;
}

bool oracle_wait_passes(uint32_t op, uint32_t value, uint32_t reference)
{
	return oracle::LattePM4_WaitPasses(op, value, reference);
}

uint32_t oracle_whole_packets(const uint32_t* words, uint32_t count, uint32_t* calls)
{
	return oracle::LattePM4_WholePackets((const uint32be*)words, count, calls);
}

uint64_t oracle_inputs(int kind, const uint32_t* regs)
{
	return kind == 0 ? oracle::LattePM4_PixelShaderInputs(regs)
		: kind == 1 ? oracle::LattePM4_VertexShaderInputs(regs) : oracle::LattePM4_GeometryShaderInputs(regs);
}

void oracle_copy(int kind, uint32_t* to, const uint32_t* from)
{
	oracle::LattePM4_CopyShaderInputs(kind == 0 ? oracle::LattePM4Inputs::Pixel
		: kind == 1 ? oracle::LattePM4Inputs::Vertex : oracle::LattePM4Inputs::Geometry, to, from);
}
