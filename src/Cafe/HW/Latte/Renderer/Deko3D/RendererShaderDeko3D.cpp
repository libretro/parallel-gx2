#include "Cafe/HW/Latte/Renderer/Deko3D/RendererShaderDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_glsl.h"
#ifdef __SWITCH2__
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_uam2.h"
#else
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_uam.h"
#endif
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_dksh.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "util/helpers/MpmcQueue.h"
#include "util/helpers/EventWake.h"
#include "util/helpers/helpers.h"

#include <thread>
#include <vector>

extern std::atomic_int g_compiled_shaders_total;
extern std::atomic_int g_compiled_shaders_async;

using ShaderDeko3DTicket = ClaimTicket<RendererShaderDeko3D>;

// every shader's Done notifies it; each waiter checks its own shader
static ImmortalEventWake s_compiledWake;

// The compile thread's room: the source as uam takes it and the module uam
// writes, each grown only past the largest stage compiled so far
static std::string s_rewritten;
static std::vector<uint8> s_module;

class _ShaderDeko3DThread
{
public:
	void Start()
	{
		if (m_active.exchange(true))
			return;
		s_rewritten.reserve(128 * 1024);
		s_module.resize(256 * 1024);
		m_thread = std::thread(&_ShaderDeko3DThread::Run, this);
	}

	void Stop()
	{
		if (!m_active.exchange(false))
			return;
		// an empty ticket: the thread leaves at it
		m_queue.push(nullptr);
		m_thread.join();
	}

	~_ShaderDeko3DThread() { Stop(); }

	void Run()
	{
		SetThreadName("dk3dShaderComp");
		while (true)
		{
			ShaderDeko3DTicket* ticket = m_queue.pop();
			if (!ticket)
			{
				if (!m_active.load(std::memory_order_relaxed))
					return;
				continue;
			}
			RendererShaderDeko3D* job = ticket->Claim();
			ticket->Release();
			if (!job)
				continue; // gone before it was compiled
			job->m_state.store(RendererShaderDeko3D::State::Compiling, std::memory_order_release);
			job->Compile();
			++g_compiled_shaders_async;
			job->SetDone();
		}
	}

	MpmcQueue<ShaderDeko3DTicket*> m_queue;

private:
	std::thread m_thread;
	std::atomic<bool> m_active{ false };
} s_shaderDeko3DThread;

RendererShaderDeko3D::RendererShaderDeko3D(dk_device* device, ShaderType type, uint64 baseHash, uint64 auxHash,
	bool isGameShader, bool isGfxPackShader, std::string glsl)
	: RendererShader(type, baseHash, auxHash, isGameShader, isGfxPackShader), m_device(device), m_glsl(std::move(glsl))
{
	m_ticket = new ShaderDeko3DTicket(this);
	s_shaderDeko3DThread.m_queue.push(m_ticket);
}

RendererShaderDeko3D::~RendererShaderDeko3D()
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
	// its code stays in the arena until the arena is emptied
}

void RendererShaderDeko3D::Init()
{
	s_shaderDeko3DThread.Start();
}

void RendererShaderDeko3D::Shutdown()
{
	s_shaderDeko3DThread.Stop();
#ifdef __SWITCH2__
	dk_uam2_done();
#endif
}

static enum dk_glsl_stage StageOf(RendererShader::ShaderType type)
{
	switch (type)
	{
	case RendererShader::ShaderType::kFragment:
		return DK_GLSL_FRAGMENT;
	case RendererShader::ShaderType::kGeometry:
		return DK_GLSL_GEOMETRY;
	default:
		return DK_GLSL_VERTEX;
	}
}

void RendererShaderDeko3D::Compile()
{
	const enum dk_glsl_stage stage = StageOf(m_type);
	char err[256];
#ifdef __SWITCH2__
	// the source as it is: rslc takes it
	const size_t n = m_glsl.size();
	const auto compile = [&] { return dk_uam2_compile(stage, m_glsl.data(), n, s_module.data(), s_module.size(), err, sizeof(err)); };
#else
	s_rewritten.resize(DK_GLSL_ROOM(m_glsl.size()));
	const auto compile = [&] { return dk_uam_compile(stage, s_rewritten.data(), s_module.data(), s_module.size(), err, sizeof(err)); };
	const size_t n = dk_glsl_rewrite(m_glsl.data(), m_glsl.size(), stage, s_rewritten.data(), s_rewritten.size(), err, sizeof(err));
#endif
	if (!n)
		cemuLog_log(LogType::Force, "deko3d: shader {:016x}_{:016x} not rewritten: {}", m_baseHash, m_auxHash, err);
	else
	{
		size_t len = compile();
		if (!len && std::strstr(err, "no room"))
		{
			// a module past the room so far: grown once, compiled again
			s_module.resize(s_module.size() * 4);
			len = compile();
		}
		dk_dksh module;
		if (!len)
			cemuLog_log(LogType::Force, "deko3d: shader {:016x}_{:016x} not compiled: {}", m_baseHash, m_auxHash, err);
		else if (!dk_dksh_read(s_module.data(), len, &module) || !dk_shader_load(m_device, &m_shader, &module))
			cemuLog_log(LogType::Force, "deko3d: shader {:016x}_{:016x} not loaded (the code arena is full, or it needs more scratch memory than there is)", m_baseHash, m_auxHash);
		else
		{
			m_valid = true;
			if (m_isGameShader)
				++g_compiled_shaders_total;
		}
		if (!m_valid)
			cemuLog_logDebug(LogType::Force, "GLSL source:\n{}", m_glsl);
	}
	// the decompiler's, for its next shader
	LatteDecompiler_SourceBuffers().Give(m_glsl);
}

void RendererShaderDeko3D::PreponeCompilation(bool isRenderThread)
{
	// uam compiles on the compile thread alone: waited for there
	WaitUntilDone();
}

void RendererShaderDeko3D::SetDone()
{
	m_state.store(State::Done, std::memory_order_release);
	s_compiledWake->Notify();
}

void RendererShaderDeko3D::WaitUntilDone()
{
	s_compiledWake->WaitUntil([this] { return m_state.load(std::memory_order_acquire) == State::Done; });
}

bool RendererShaderDeko3D::IsCompiled()
{
	return m_state.load(std::memory_order_acquire) == State::Done;
}

bool RendererShaderDeko3D::WaitForCompiled()
{
	WaitUntilDone();
	return true;
}
