#pragma once

#include "Cafe/HW/Latte/Renderer/Renderer.h"
#include "Cafe/HW/Latte/Core/LatteConst.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_device.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_texture.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_copy.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_buffer.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_bind.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_state.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_present.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_motion.h"

#include <array>
#include <memory>
#include <vector>

class LatteTextureD3D12;
class LatteTextureViewD3D12;
class CachedFBOD3D12;

// The Direct3D 12 renderer: the core's Renderer over the C89 layers in this
// directory (d3d12_device, d3d12_texture, d3d12_state, d3d12_copy,
// d3d12_buffer, d3d12_bind, d3d12_present), on the frontend's device and
// queue, with command lists of its own that only the GPU thread records:
// the objects - textures, views, framebuffers, shaders, buffers, reads,
// queries - what the core sets for a draw, and the draw
// (RendererD3D12Draw.cpp), whose pipeline is made on the compile threads;
// presentation (RendererD3D12Present.cpp).
class RendererD3D12 : public Renderer
{
public:
	// Over the frontend's @device and @queue; IsReady() false where a layer
	// could not be made (logged)
	RendererD3D12(ID3D12Device* device, ID3D12CommandQueue* queue);
	~RendererD3D12() override;

	static RendererD3D12* GetInstance() { return (RendererD3D12*)g_renderer.get(); }
	bool IsReady() const { return m_ready; }

	d3d12_device* GetDevice() const { return m_d; }
	d3d12_buffers& GetBuffers() { return m_buffers; }
	d3d12_readback_pool& GetReadbacks() { return m_readbacks; }
	uint32 GetFormatCaps() const { return m_caps; }

	// the host format of a surface format, as latte_format_choose picks it
	// for this device: DXGI_FORMAT_UNKNOWN where there is none
	DXGI_FORMAT GetHostFormat(Latte::E_GX2SURFFMT format, bool isDepth, bool* isAlternate = nullptr) const;

	void Shutdown() override;
	bool IsPadWindowActive() override { return false; }
	// streamout as the decompiler writes it into a storage buffer (u<n>)
	bool UseTFViaSSBO() const override { return true; }

	// presentation (RendererD3D12Present.cpp): the screens composited into
	// an image of the output size as Vulkan's are, which the swap copies
	// into the next of the frontend's frames and publishes; retro_run
	// shows it (d3d12_present_show)
	void ClearColorbuffer(bool padView) override {}
	void DrawEmptyFrame(bool mainWindow) override {}
	void SwapBuffers(bool swapTV, bool swapDRC) override;
	void DrawBackbufferQuad(LatteTextureView* texView, RendererOutputShader* shader, bool useLinearTexFilter, sint32 imageX,
		sint32 imageY, sint32 imageWidth, sint32 imageHeight, bool padView, bool clearBackground) override;
	bool BeginFrame(bool mainWindow) override { return false; }

	// the frontend's side, once the renderer is made (owned from then on)
	void SetPresent(d3d12_present* present) { m_present = present; }
	d3d12_present* GetPresent() const { return m_present; }
	// the composite at the output size, made again where it changes
	void CreatePresentationImage(uint32 width, uint32 height);
	uint32 m_presentWidth{}, m_presentHeight{};
	bool m_presentHasContent{};

	void Flush(bool waitIdle = false) override;
	void NotifyLatteCommandProcessorIdle() override;

	// render targets
	void renderTarget_setViewport(float x, float y, float width, float height, float nearZ, float farZ, bool halfZ = false) override;
	void renderTarget_setScissor(sint32 scissorX, sint32 scissorY, sint32 scissorWidth, sint32 scissorHeight) override;
	LatteCachedFBO* rendertarget_createCachedFBO(uint64 key) override;
	void rendertarget_deleteCachedFBO(LatteCachedFBO* fbo) override;
	void rendertarget_bindFramebufferObject(LatteCachedFBO* cfbo) override;

	// textures
	void* texture_acquireTextureUploadBuffer(uint32 size) override;
	void texture_releaseTextureUploadBuffer(uint8* mem) override {}
	TextureDecoder* texture_chooseDecodedFormat(Latte::E_GX2SURFFMT format, bool isDepth, Latte::E_DIM dim, uint32 width, uint32 height) override;
	void texture_clearSlice(LatteTexture* hostTexture, sint32 sliceIndex, sint32 mipIndex) override;
	void texture_loadSlice(LatteTexture* hostTexture, sint32 width, sint32 height, sint32 depth, void* pixelData, sint32 sliceIndex,
		sint32 mipIndex, uint32 compressedImageSize) override;
	void texture_clearColorSlice(LatteTexture* hostTexture, sint32 sliceIndex, sint32 mipIndex, float r, float g, float b, float a) override;
	void texture_clearDepthSlice(LatteTexture* hostTexture, uint32 sliceIndex, sint32 mipIndex, bool clearDepth, bool clearStencil,
		float depthValue, uint32 stencilValue) override;
	LatteTexture* texture_createTextureEx(Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress, Latte::E_GX2SURFFMT format,
		uint32 width, uint32 height, uint32 depth, uint32 pitch, uint32 mipLevels, uint32 swizzle, Latte::E_HWTILEMODE tileMode,
		bool isDepth) override;
	void texture_setLatteTexture(LatteTextureView* textureView, uint32 textureUnit) override;
	void texture_copyImageSubData(LatteTexture* src, sint32 srcMip, sint32 effectiveSrcX, sint32 effectiveSrcY, sint32 srcSlice,
		LatteTexture* dst, sint32 dstMip, sint32 effectiveDstX, sint32 effectiveDstY, sint32 dstSlice, sint32 effectiveCopyWidth,
		sint32 effectiveCopyHeight, sint32 srcDepth) override;
	LatteTextureReadbackInfo* texture_createReadback(LatteTextureView* textureView) override;
	void surfaceCopy_copySurfaceWithFormatConversion(LatteTexture* sourceTexture, sint32 srcMip, sint32 srcSlice,
		LatteTexture* destinationTexture, sint32 dstMip, sint32 dstSlice, sint32 width, sint32 height) override;

	// buffers
	void bufferCache_init(const sint32 bufferSize) override;
	void bufferCache_upload(uint8* buffer, sint32 size, uint32 bufferOffset) override;
	void bufferCache_copy(uint32 srcOffset, uint32 dstOffset, uint32 size) override;
	void bufferCache_copyStreamoutToMainBuffer(uint32 srcOffset, uint32 dstOffset, uint32 size) override;
	void buffer_bindVertexBuffers(std::span<BindBufferParam> bindings) override;
	void buffer_bindUniformBuffer(LatteConst::ShaderType shaderType, uint32 bufferIndex, uint32 offset, uint32 size) override;

	RendererShader* shader_create(RendererShader::ShaderType type, uint64 baseHash, uint64 auxHash, std::string source,
		bool compileAsync, bool isGfxPackSource) override;

	// streamout
	void streamout_setupXfbBuffer(uint32 bufferIndex, sint32 ringBufferOffset, uint32 rangeAddr, uint32 rangeSize) override;
	void streamout_begin() override {}
	void streamout_rendererFinishDrawcall() override;

	// draws (RendererD3D12Draw.cpp)
	void draw_beginSequence() override;
	void draw_execute(uint32 baseVertex, uint32 baseInstance, uint32 instanceCount, uint32 count, MPTR indexDataMPTR,
		Latte::LATTE_VGT_DMA_INDEX_TYPE::E_INDEX_TYPE indexType, const LatteDrawcallContext& drawcallContext) override;
	void draw_endSequence() override {}

	// indices
	IndexAllocation indexData_reserveIndexMemory(uint32 size) override;
	void indexData_releaseIndexMemory(IndexAllocation& allocation) override;
	void indexData_uploadIndexMemory(IndexAllocation& allocation) override {}

	// occlusion queries
	LatteQueryObject* occlusionQuery_create() override;
	void occlusionQuery_destroy(LatteQueryObject* queryObj) override;
	void occlusionQuery_flush() override;
	void occlusionQuery_updateState() override {}

	// what the next draw has: the view bound to each texture unit (by the
	// core's numbering, LATTE_CEMU_*_TEX_UNIT_BASE + unit), each uniform
	// buffer's offset in the cache by stage, streamout's offsets
	static constexpr uint32 kTexUnits = LATTE_CEMU_GS_TEX_UNIT_BASE + LATTE_NUM_MAX_TEX_UNITS;
	LatteTextureViewD3D12* m_texUnit[kTexUnits]{};
	uint32 m_ubOffset[3][LATTE_NUM_MAX_UNIFORM_BUFFERS]{};
	sint32 m_soOffset[LATTE_NUM_STREAMOUT_BUFFER]{};
	uint32 m_soMask{};
	CachedFBOD3D12* m_fbo{};
	D3D12_VIEWPORT m_viewport{};
	D3D12_RECT m_scissor{};
	d3d12_binds m_binds{};

	// the frontend's temporal upscaler (upscaler.h, d3d12_motion.h): its
	// motion vector pass, where the frontend has an upscaler
	d3d12_motion* GetMotionPass() const { return m_motion; }

private:
	void draw_fillUniformVars(struct LatteDecompilerShader* shader, uint32 stage);
	void draw_bindResources(struct LatteDecompilerShader* shader);
	// a draw into the scene: whether it is (its viewport jittered), and,
	// once drawn, recorded for the motion pass
	bool draw_upscalerScene();
	void draw_upscalerRecord(struct LatteDecompilerShader* vs, class RendererShaderD3D12* vsStage, const d3d12_pipeline_state& state,
		uint32 baseVertex, uint32 baseInstance, uint32 instanceCount, uint32 count, MPTR indexDataMPTR, bool indexed,
		uint32 hostIndexCount, uint32 indexMax);
	void Upscaler_BeginFrame();
	void Upscaler_Present(LatteTextureD3D12* picture, bool tvAlone);

	d3d12_motion* m_motion{};
	LatteTextureViewD3D12* m_motionSceneView{}; // what this frame's scene draws drew into
	uint32 m_motionFrame{};
	bool m_motionSubmitted{};

	bool m_skipSequence{};
	bool m_rasterKill{}; // the sequence only writes streamout
	uint32 m_verticesPerInstance{};
	sint32 m_drawBase[2]{}; // the draw's base vertex and instance, for uf_drawBase
	bool m_ready{};
	d3d12_device* m_d{};
	d3d12_copy* m_copy{};
	d3d12_buffers m_buffers{};
	bool m_buffersMade{};
	d3d12_readback_pool m_readbacks{};
	std::unique_ptr<d3d12_sampler_cache> m_samplers;
	uint32 m_caps{};
	d3d12_present* m_present{};
	d3d12_texture m_composite{};
	std::array<int, 10> m_presentArrangement{};
	bool m_framePending{};
	std::vector<uint8> m_upload; // grown only past the largest slice
};
