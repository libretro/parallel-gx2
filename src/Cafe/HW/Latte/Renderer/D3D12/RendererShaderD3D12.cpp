#include "Cafe/HW/Latte/Renderer/D3D12/RendererShaderD3D12.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/RslcGlsl.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "util/helpers/MpmcQueue.h"
#include "util/helpers/EventWake.h"
#include "util/helpers/ThreadOwned.h"
#include "util/helpers/helpers.h"
#include "Cafe/HW/Latte/Renderer/glsl_motion.h"

#include <thread>
#include <vector>

extern std::atomic_int g_compiled_shaders_total;

using D3D12JobTicket = ClaimTicket<D3D12Job>;

// every job's Done notifies it; each waiter checks its own job
static ImmortalEventWake s_doneWake;

// A thread's room: the source as rslc takes it, and d3d12_shader_make's
// scratch, both grown only past the largest shader the thread has compiled
struct D3D12JobRoom
{
	std::string glsl;
	std::string motion; // a vertex stage's motion variant (glsl_motion.h)
	d3d12_shader_scratch scratch{};
	~D3D12JobRoom() { d3d12_shader_scratch_free(&scratch); }
};

static D3D12JobRoom& RoomOfThread()
{
	thread_local D3D12JobRoom* t_room;
	return ThreadOwned(t_room);
}

class _D3D12JobPool
{
public:
	void Start()
	{
		if (m_active.exchange(true))
			return;
		for (uint32 i = 0; i < 2; ++i)
			m_threads.emplace_back(&_D3D12JobPool::Run, this);
	}

	void Stop()
	{
		if (!m_active.exchange(false))
			return;
		// one empty ticket a thread, each leaving at one
		for (size_t i = 0; i < m_threads.size(); ++i)
			m_queue.push(nullptr);
		for (auto& t : m_threads)
			t.join();
		m_threads.clear();
	}

	~_D3D12JobPool() { Stop(); }

	void Run()
	{
		SetThreadName("d3d12Compile");
		D3D12JobRoom& room = RoomOfThread();
		room.glsl.reserve(64 * 1024);
		while (true)
		{
			D3D12JobTicket* ticket = m_queue.pop();
			if (!ticket)
			{
				if (!m_active.load(std::memory_order_relaxed))
					return;
				continue;
			}
			D3D12Job* job = ticket->Claim();
			ticket->Release();
			if (job)
				job->Execute(room.scratch);
		}
	}

	MpmcQueue<D3D12JobTicket*> m_queue;

private:
	std::vector<std::thread> m_threads;
	std::atomic<bool> m_active{ false };
} s_d3d12JobPool;

void D3D12Job::Init()
{
	s_d3d12JobPool.Start();
}

void D3D12Job::Shutdown()
{
	s_d3d12JobPool.Stop();
}

void D3D12Job::Queue()
{
	m_ticket = new D3D12JobTicket(this);
	s_d3d12JobPool.m_queue.push(m_ticket);
}

void D3D12Job::Execute(d3d12_shader_scratch& scratch)
{
	m_state.store(State::Running, std::memory_order_release);
	Run(scratch);
	m_state.store(State::Done, std::memory_order_release);
	s_doneWake->Notify();
}

void D3D12Job::Retire()
{
	if (!m_ticket)
		return;
	// never taken: the queue lets go of the ticket without touching this;
	// being done: done first
	if (m_ticket->Claim() == nullptr)
		WaitDone();
	m_ticket->Release();
	m_ticket = nullptr;
}

void D3D12Job::WaitDone()
{
	s_doneWake->WaitUntil([this] { return m_state.load(std::memory_order_acquire) == State::Done; });
}

void D3D12Job::RunNow()
{
	// taken out of its ticket here, it is this thread's to do
	if (!(m_ticket && m_ticket->Claim() != nullptr))
	{
		WaitDone();
		return;
	}
	Execute(RoomOfThread().scratch);
}

static std::atomic<uint64> s_nextShaderId{ 1 };

RendererShaderD3D12::RendererShaderD3D12(ShaderType type, uint64 baseHash, uint64 auxHash, bool isGameShader,
	bool isGfxPackShader, std::string glsl)
	: RendererShader(type, baseHash, auxHash, isGameShader, isGfxPackShader), m_glsl(std::move(glsl)),
	  m_id(s_nextShaderId.fetch_add(1, std::memory_order_relaxed))
{
	Queue();
}

RendererShaderD3D12::~RendererShaderD3D12()
{
	Retire();
	d3d12_shader_free(&m_shader);
	d3d12_shader_free(&m_motion);
}

std::atomic<bool> RendererShaderD3D12::s_motion{ false };

enum d3d12_stage RendererShaderD3D12::GetStage() const
{
	switch (m_type)
	{
	case ShaderType::kFragment:
		return D3D12_STAGE_PIXEL;
	case ShaderType::kGeometry:
		return D3D12_STAGE_GEOMETRY;
	default:
		return D3D12_STAGE_VERTEX;
	}
}

void RendererShaderD3D12::Run(d3d12_shader_scratch& scratch)
{
	D3D12JobRoom& room = RoomOfThread();
	RslcGlslInto(m_glsl, false, room.glsl);
	// y as the decompiler writes it: Vulkan draws it through a viewport of
	// negative height, Direct3D's own viewport maps it the same way
	char err[512];
	if (!d3d12_shader_make(&m_shader, GetStage(), room.glsl.data(), room.glsl.size(), &scratch, err, sizeof(err)))
	{
		cemuLog_log(LogType::Force, "Direct3D 12: shader {:016x}_{:016x} not made: {}", m_baseHash, m_auxHash, err);
		cemuLog_logDebug(LogType::Force, "GLSL source:\n{}", m_glsl);
	}
	else
	{
		if (m_isGameShader)
			++g_compiled_shaders_total;
		// the motion variant, where the upscaler's pass is there: made here,
		// on a compile thread, never where a frame is drawn
		if (m_type == ShaderType::kVertex && s_motion.load(std::memory_order_relaxed))
		{
			const size_t need = GLSL_MOTION_ROOM(room.glsl.size());
			if (room.motion.size() < need)
				room.motion.resize(need);
			unsigned location = 0;
			const size_t n = glsl_motion_variant(room.glsl.data(), room.glsl.size(), room.motion.data(), room.motion.size(), &location);
			if (n && d3d12_shader_make(&m_motion, D3D12_STAGE_VERTEX, room.motion.data(), n, &scratch, err, sizeof(err)))
				m_motionLocation = location;
			else if (n)
				cemuLog_log(LogType::Force, "Direct3D 12: shader {:016x}_{:016x} has no motion variant: {}", m_baseHash, m_auxHash, err);
		}
	}
	// the decompiler's, for its next shader
	LatteDecompiler_SourceBuffers().Give(m_glsl);
}

void RendererShaderD3D12::PreponeCompilation(bool isRenderThread)
{
	RunNow();
}

static void CopyStage(d3d12_shader& to, const d3d12_shader* from)
{
	if (!from || !from->code)
		return;
	to.stage = from->stage;
	to.code = malloc(from->size);
	if (!to.code)
		return;
	memcpy(to.code, from->code, from->size);
	to.size = from->size;
}

PipelineD3D12::PipelineD3D12(d3d12_device* d, const d3d12_pipeline_state& state, const d3d12_shader* vs, const d3d12_shader* gs,
	const d3d12_shader* ps)
	: m_d(d), m_state(state)
{
	CopyStage(m_stages[0], vs);
	CopyStage(m_stages[1], gs);
	CopyStage(m_stages[2], ps);
	Queue();
}

PipelineD3D12::~PipelineD3D12()
{
	Retire();
	if (m_pso)
		d3d12_device_release(m_d, (IUnknown*)m_pso);
	for (auto& s : m_stages)
		d3d12_shader_free(&s);
}

void PipelineD3D12::Run(d3d12_shader_scratch& scratch)
{
	HRESULT hr = S_OK;
	m_pso = d3d12_pipeline_make(m_d, &m_state, &m_stages[0], m_stages[1].code ? &m_stages[1] : nullptr,
		m_stages[2].code ? &m_stages[2] : nullptr, &hr);
	if (!m_pso)
		cemuLog_log(LogType::Force, "Direct3D 12: a pipeline was refused ({:08x})", (uint32)hr);
	// the stages' copies no longer needed
	for (auto& s : m_stages)
		d3d12_shader_free(&s);
}
