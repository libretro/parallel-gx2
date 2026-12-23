#include "Cafe/HW/Latte/Renderer/D3D11/RendererShaderD3D11.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/RslcGlsl.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "util/helpers/MpmcQueue.h"
#include "util/helpers/EventWake.h"
#include "util/helpers/ThreadOwned.h"
#include "util/helpers/helpers.h"

#include <thread>
#include <vector>

extern std::atomic_int g_compiled_shaders_total;
extern std::atomic_int g_compiled_shaders_async;

using ShaderD3D11Ticket = ClaimTicket<RendererShaderD3D11>;

// every shader's Done notifies it; each waiter checks its own shader
static ImmortalEventWake s_compiledWake;

// A thread's room: the source as rslc takes it, and d3d11_shader_make_in's
// scratch, both grown only past the largest shader the thread has compiled
struct ShaderD3D11Room
{
	std::string glsl;
	d3d11_shader_scratch scratch{};
	~ShaderD3D11Room() { d3d11_shader_scratch_free(&scratch); }
};

static ShaderD3D11Room& RoomOfThread()
{
	thread_local ShaderD3D11Room* t_room;
	return ThreadOwned(t_room);
}

class _ShaderD3D11ThreadPool
{
public:
	void Start()
	{
		if (m_active.exchange(true))
			return;
		for (uint32 i = 0; i < 2; ++i)
			m_threads.emplace_back(&_ShaderD3D11ThreadPool::Run, this);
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

	~_ShaderD3D11ThreadPool() { Stop(); }

	void Run()
	{
		SetThreadName("d3d11ShaderComp");
		ShaderD3D11Room& room = RoomOfThread();
		room.glsl.reserve(64 * 1024);
		while (true)
		{
			ShaderD3D11Ticket* ticket = m_queue.pop();
			if (!ticket)
			{
				if (!m_active.load(std::memory_order_relaxed))
					return;
				continue;
			}
			RendererShaderD3D11* job = ticket->Claim();
			ticket->Release();
			if (!job)
				continue; // compiled by PreponeCompilation, or gone
			job->m_state.store(RendererShaderD3D11::State::Compiling, std::memory_order_release);
			job->Compile(room.scratch);
			++g_compiled_shaders_async;
			job->SetDone();
		}
	}

	MpmcQueue<ShaderD3D11Ticket*> m_queue;

private:
	std::vector<std::thread> m_threads;
	std::atomic<bool> m_active{ false };
} s_shaderD3D11Pool;

RendererShaderD3D11::RendererShaderD3D11(d3d11_device* device, ShaderType type, uint64 baseHash, uint64 auxHash,
	bool isGameShader, bool isGfxPackShader, std::string glsl)
	: RendererShader(type, baseHash, auxHash, isGameShader, isGfxPackShader), m_device(device), m_glsl(std::move(glsl))
{
	m_ticket = new ShaderD3D11Ticket(this);
	s_shaderD3D11Pool.m_queue.push(m_ticket);
}

RendererShaderD3D11::~RendererShaderD3D11()
{
	if (m_ticket)
	{
		// never compiled: the queue lets go of the ticket without touching
		// this; being compiled: done first
		if (m_ticket->Claim() == nullptr)
			WaitUntilDone();
		m_ticket->Release();
		m_ticket = nullptr;
	}
	d3d11_shader_free(&m_shader);
}

void RendererShaderD3D11::Init()
{
	s_shaderD3D11Pool.Start();
}

void RendererShaderD3D11::Shutdown()
{
	s_shaderD3D11Pool.Stop();
}

enum d3d11_stage RendererShaderD3D11::GetStage() const
{
	switch (m_type)
	{
	case ShaderType::kFragment:
		return D3D11_STAGE_PIXEL;
	case ShaderType::kGeometry:
		return D3D11_STAGE_GEOMETRY;
	default:
		return D3D11_STAGE_VERTEX;
	}
}

void RendererShaderD3D11::Compile(d3d11_shader_scratch& scratch)
{
	ShaderD3D11Room& room = RoomOfThread();
	RslcGlslInto(m_glsl, false, room.glsl);
	const enum d3d11_stage stage = GetStage();
	// y turned in the last stage before the rasterizer: a geometry stage, or
	// a vertex stage with none after it (one feeding a geometry stage writes
	// its outputs for it, V2G_LAYOUT, and no position)
	const bool flipY = stage == D3D11_STAGE_GEOMETRY ||
		(stage == D3D11_STAGE_VERTEX && room.glsl.find("#define V2G_LAYOUT") == std::string::npos);
	char err[512];
	if (!d3d11_shader_make_in(m_device, &m_shader, stage, flipY, room.glsl.data(), room.glsl.size(), &scratch, err, sizeof(err)))
	{
		cemuLog_log(LogType::Force, "Direct3D 11: shader {:016x}_{:016x} not made: {}", m_baseHash, m_auxHash, err);
		cemuLog_logDebug(LogType::Force, "GLSL source:\n{}", m_glsl);
	}
	else if (m_isGameShader)
		++g_compiled_shaders_total;
	// the decompiler's, for its next shader
	LatteDecompiler_SourceBuffers().Give(m_glsl);
}

void RendererShaderD3D11::PreponeCompilation(bool isRenderThread)
{
	// taken out of its ticket here, it is this thread's to compile
	if (!(m_ticket && m_ticket->Claim() != nullptr))
	{
		WaitUntilDone();
		--g_compiled_shaders_async;
		return;
	}
	m_state.store(State::Compiling, std::memory_order_release);
	Compile(RoomOfThread().scratch);
	SetDone();
}

void RendererShaderD3D11::SetDone()
{
	m_state.store(State::Done, std::memory_order_release);
	s_compiledWake->Notify();
}

void RendererShaderD3D11::WaitUntilDone()
{
	s_compiledWake->WaitUntil([this] { return m_state.load(std::memory_order_acquire) == State::Done; });
}

bool RendererShaderD3D11::IsCompiled()
{
	return m_state.load(std::memory_order_acquire) == State::Done;
}

bool RendererShaderD3D11::WaitForCompiled()
{
	WaitUntilDone();
	return true;
}
