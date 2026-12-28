#include "Cafe/HW/Latte/Core/LattePM4Scan.h"
#include "Cafe/HW/Latte/Core/pm4_scan.h"

// the read ahead itself, in C (pm4_scan.c): the reader's callbacks handed
// through, the scan's state carried back
namespace
{
	const uint32_t* MapThrough(void* ctx, uint32_t physAddr, uint32_t count)
	{
		LattePM4Scan* scan = static_cast<LattePM4Scan*>(ctx);
		return reinterpret_cast<const uint32_t*>(scan->map(scan->ctx, physAddr, count));
	}

	bool DrawThrough(void* ctx, uint32_t* regs)
	{
		LattePM4Scan* scan = static_cast<LattePM4Scan*>(ctx);
		return scan->onDraw(scan->ctx, regs);
	}
}

static_assert(sizeof(uint32be) == sizeof(uint32_t), "guest words as they are in memory");

void LattePM4_Scan(LattePM4Scan& scan, const uint32be* words, uint32 count)
{
	pm4_scan_t s;
	s.regs = scan.regs;
	s.map = MapThrough;
	s.on_draw = DrawThrough;
	s.ctx = &scan;
	s.max_depth = scan.maxDepth;
	s.semaphore_waits = scan.semaphoreWaits;
	s.max_packets = scan.maxPackets;
	pm4_scan(&s, reinterpret_cast<const uint32_t*>(words), count);
	scan.semaphoreWaits = s.semaphore_waits;
	scan.draws = s.draws;
	scan.called = s.called;
	scan.end = (LattePM4Scan::End)s.end;
}

static_assert((int)LattePM4Scan::End::Done == PM4_END_DONE && (int)LattePM4Scan::End::Stopped == PM4_END_STOPPED &&
	(int)LattePM4Scan::End::Waited == PM4_END_WAITED && (int)LattePM4Scan::End::Unreadable == PM4_END_UNREADABLE &&
	(int)LattePM4Scan::End::Limit == PM4_END_LIMIT, "the same ends");

bool LattePM4_WaitPasses(uint32 compareOp, uint32 value, uint32 reference)
{
	return pm4_wait_passes(compareOp, value, reference);
}

uint32 LattePM4_WholePackets(const uint32be* words, uint32 count, uint32* calls)
{
	return pm4_whole_packets(reinterpret_cast<const uint32_t*>(words), count, calls);
}

uint64 LattePM4_PixelShaderInputs(const uint32* regs)
{
	return pm4_pixel_inputs(regs);
}

uint64 LattePM4_VertexShaderInputs(const uint32* regs)
{
	return pm4_vertex_inputs(regs);
}

uint64 LattePM4_GeometryShaderInputs(const uint32* regs)
{
	return pm4_geometry_inputs(regs);
}

void LattePM4_CopyShaderInputs(LattePM4Inputs kind, uint32* to, const uint32* from)
{
	pm4_copy_inputs(kind == LattePM4Inputs::Pixel ? PM4_INPUTS_PIXEL
		: kind == LattePM4Inputs::Vertex ? PM4_INPUTS_VERTEX : PM4_INPUTS_GEOMETRY, to, from);
}
