#pragma once

#include "Cafe/HW/Latte/Renderer/RendererShader.h"
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_device.h"
#include "util/helpers/ClaimTicket.h"
#include "util/helpers/PoolNew.h"

#include <atomic>
#include <string>

// A stage of the Direct3D 11 renderer: the decompiler's GLSL (Vulkan's
// dialect) compiled by rslc to DXBC and made on one of two compile threads,
// as RendererShaderVk's are, or on the thread that needs it first
// (PreponeCompilation). The device is free-threaded; each compile thread has
// its own scratch (d3d11_shader_make_in). No lock: the state is atomic and
// which thread compiles a queued shader is decided by its ticket.
class RendererShaderD3D11 : public RendererShader, public PoolNew<RendererShaderD3D11>
{
	friend class _ShaderD3D11ThreadPool;

	enum class State : uint32
	{
		Queued,
		Compiling,
		Done
	};

public:
	RendererShaderD3D11(d3d11_device* device, ShaderType type, uint64 baseHash, uint64 auxHash, bool isGameShader,
		bool isGfxPackShader, std::string glsl);
	~RendererShaderD3D11() override;

	static void Init();
	static void Shutdown();

	void PreponeCompilation(bool isRenderThread) override;
	bool IsCompiled() override;
	bool WaitForCompiled() override;

	// the stage once compiled: its shader NULL where rslc or Direct3D refused it
	const d3d11_shader& GetShader() const { return m_shader; }
	enum d3d11_stage GetStage() const;

private:
	void Compile(d3d11_shader_scratch& scratch);
	void SetDone();
	void WaitUntilDone();

	d3d11_device* m_device;
	std::string m_glsl;
	d3d11_shader m_shader{};
	std::atomic<State> m_state{ State::Queued };
	ClaimTicket<RendererShaderD3D11>* m_ticket{ nullptr };
};
