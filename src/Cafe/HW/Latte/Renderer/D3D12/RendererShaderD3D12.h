#pragma once

#include "Cafe/HW/Latte/Renderer/RendererShader.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_state.h"
#include "util/helpers/ClaimTicket.h"
#include "util/helpers/PoolNew.h"

#include <atomic>
#include <string>

// Work for the Direct3D 12 renderer's two compile threads: a stage to
// compile, a pipeline to make. Done by a compile thread, or by the thread
// that needs it first (RunNow); no lock: the state is atomic and which
// thread does a queued job is decided by its ticket (ClaimTicket). A job
// leaves the queue in its destructor (Retire), before what it works on goes.
class D3D12Job
{
	friend class _D3D12JobPool;

public:
	static void Init();
	static void Shutdown();

	bool IsDone() const { return m_state.load(std::memory_order_acquire) == State::Done; }
	void WaitDone();
	// done here and now, or waited for where a compile thread has it
	void RunNow();

protected:
	enum class State : uint32
	{
		Queued,
		Running,
		Done
	};

	virtual ~D3D12Job() = default;
	void Queue();
	// out of the queue, or done first where a thread has it: called first
	// in each job's destructor
	void Retire();
	// the job, with the thread's room for rslc
	virtual void Run(d3d12_shader_scratch& scratch) = 0;

private:
	void Execute(d3d12_shader_scratch& scratch);

	std::atomic<State> m_state{ State::Queued };
	ClaimTicket<D3D12Job>* m_ticket{ nullptr };
};

// A stage of the Direct3D 12 renderer: the decompiler's GLSL (Vulkan's
// dialect) compiled by rslc to DXIL. The renderer does not draw geometry
// stages yet: the draws that need one are not drawn.
class RendererShaderD3D12 : public RendererShader, public D3D12Job, public PoolNew<RendererShaderD3D12>
{
public:
	RendererShaderD3D12(ShaderType type, uint64 baseHash, uint64 auxHash, bool isGameShader, bool isGfxPackShader,
		std::string glsl);
	~RendererShaderD3D12() override;

	void PreponeCompilation(bool isRenderThread) override;
	bool IsCompiled() override { return IsDone(); }
	bool WaitForCompiled() override
	{
		WaitDone();
		return true;
	}

	// the stage once compiled: no code where rslc refused it
	const d3d12_shader& GetShader() const { return m_shader; }
	enum d3d12_stage GetStage() const;
	// unique for as long as the process runs: a pipeline's key
	uint64 GetId() const { return m_id; }
	// a vertex stage's motion variant for the upscaler's pass (glsl_motion.h),
	// once compiled: no code where there is none; its outputs' location
	const d3d12_shader& GetMotion() const { return m_motion; }
	unsigned GetMotionLocation() const { return m_motionLocation; }
	// whether vertex stages are compiled with their motion variants: set
	// before any is (the renderer, where the frontend has an upscaler)
	static void SetMotion(bool on) { s_motion.store(on, std::memory_order_relaxed); }

private:
	void Run(d3d12_shader_scratch& scratch) override;

	static std::atomic<bool> s_motion;
	std::string m_glsl;
	d3d12_shader m_shader{};
	d3d12_shader m_motion{};
	unsigned m_motionLocation{};
	uint64 m_id;
};

// A pipeline: its state and its stages' DXIL (copied, so that it does not
// depend on the stages living), made on a compile thread
class PipelineD3D12 : public D3D12Job, public PoolNew<PipelineD3D12>
{
public:
	PipelineD3D12(d3d12_device* d, const d3d12_pipeline_state& state, const d3d12_shader* vs, const d3d12_shader* gs,
		const d3d12_shader* ps);
	~PipelineD3D12() override;

	// once done: nullptr where Direct3D refused it
	ID3D12PipelineState* Get() const { return m_pso; }

private:
	void Run(d3d12_shader_scratch& scratch) override;

	d3d12_device* m_d;
	d3d12_pipeline_state m_state;
	d3d12_shader m_stages[3]{};
	ID3D12PipelineState* m_pso{};
};
