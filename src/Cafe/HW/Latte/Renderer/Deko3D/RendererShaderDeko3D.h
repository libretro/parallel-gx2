#pragma once

#include "Cafe/HW/Latte/Renderer/RendererShader.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_device.h"
#include "util/helpers/ClaimTicket.h"
#include "util/helpers/PoolNew.h"

#include <atomic>
#include <string>

// A stage of the deko3d renderer: the decompiler's GLSL (Direct3D's
// dialect, Deko3D/dk_glsl.h) as a DKSH module, one made ahead or the
// title's cache's (dk_baked.h) or else rewritten for uam and compiled by
// it, loaded into the device's code arena, all on the renderer's
// compile thread - one, as uam keeps one GL context of mesa's for the
// process - when the shader is made, ahead of the draws that use it: a
// shader cache's at its load, a new one's when the core first sees it.
// Never on the GPU thread: PreponeCompilation waits for the compile
// thread to get to it (the shader cache's load, which waits for each one
// anyway). No lock: the state is atomic and the ticket decides who has the
// job (ClaimTicket).
class RendererShaderDeko3D : public RendererShader, public PoolNew<RendererShaderDeko3D>
{
	friend class _ShaderDeko3DThread;

	enum class State : uint32
	{
		Queued,
		Compiling,
		Done
	};

public:
	RendererShaderDeko3D(dk_device* device, ShaderType type, uint64 baseHash, uint64 auxHash, bool isGameShader,
		bool isGfxPackShader, std::string glsl);
	~RendererShaderDeko3D() override;

	static void Init();
	static void Shutdown();

	// The title's modules (DKSH) from its cache file, a file for each
	// console, and what is compiled kept in it
	static void ShaderCacheLoading_begin(uint64 cacheTitleId);
	static void ShaderCacheLoading_Close();

	void PreponeCompilation(bool isRenderThread) override;
	bool IsCompiled() override;
	bool WaitForCompiled() override;

	// the stage once compiled: nullptr where uam refused it or the code
	// arena was full
	const DkShader* GetShader() const { return m_valid ? &m_shader : nullptr; }

private:
	void Compile();
	size_t CompileModule(char* err, size_t errCap);
	bool Load(const uint8* dksh, size_t size);
	void SetDone();
	void WaitUntilDone();

	dk_device* m_device;
	std::string m_glsl;
	DkShader m_shader{};
	bool m_valid{};
	std::atomic<State> m_state{ State::Queued };
	ClaimTicket<RendererShaderDeko3D>* m_ticket{ nullptr };
};
