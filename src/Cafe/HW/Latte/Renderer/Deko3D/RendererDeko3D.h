#pragma once

#include "Cafe/HW/Latte/Renderer/Renderer.h"
#include "Cafe/HW/Latte/Core/LatteConst.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_device.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_buffer.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_bind.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_texture.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_present.h"

#include <array>
#include <vector>

class LatteTextureViewDeko3D;
class CachedFBODeko3D;

// The deko3d renderer (Nintendo Switch): the core's Renderer over the C89
// layers in this directory (dk_device, dk_buffer, dk_texture, dk_bind,
// dk_state, dk_format, dk_glsl, dk_present), on a queue of its own on the
// frontend's device, which only the GPU thread records to: the objects -
// textures, views, framebuffers, shaders, buffers, reads, queries - what
// the core sets for a draw, and the draw (RendererDeko3DDraw.cpp), all of
// whose state is set on the command buffer: there are no pipelines, so a
// new state never compiles anything. Presentation comes on top
// (RendererDeko3DPresent.cpp).
class RendererDeko3D : public Renderer
{
public:
	// On the frontend's @device (made with its origin at its lower left
	// where @originLowerLeft); IsReady() false where a layer could not be
	// made (logged)
	RendererDeko3D(DkDevice device, bool originLowerLeft);
	~RendererDeko3D() override;

	static RendererDeko3D* GetInstance() { return (RendererDeko3D*)g_renderer.get(); }
	bool IsReady() const { return m_ready; }

	dk_device* GetDevice() const { return m_d; }
	dk_buffers& GetBuffers() { return m_buffers; }
	dk_readbacks* GetReadbacks() { return &m_readbacks; }

	// the host format of a surface format, as latte_format_choose picks it
	// for deko3d: DkImageFormat_None where there is none
	DkImageFormat GetHostFormat(Latte::E_GX2SURFFMT format, bool isDepth, bool* isAlternate = nullptr) const;

	void Shutdown() override;
	bool IsPadWindowActive() override { return false; }
	// streamout as the decompiler writes it into a storage buffer
	bool UseTFViaSSBO() const override { return true; }

	// presentation (RendererDeko3DPresent.cpp): the screens composited into
	// an image of the output size as Vulkan's are, which the swap copies
	// into one of the presentation images and publishes (dk_present.h)
	void ClearColorbuffer(bool padView) override {}
	void DrawEmptyFrame(bool mainWindow) override {}
	void SwapBuffers(bool swapTV, bool swapDRC) override;
	void DrawBackbufferQuad(LatteTextureView* texView, RendererOutputShader* shader, bool useLinearTexFilter, sint32 imageX,
		sint32 imageY, sint32 imageWidth, sint32 imageHeight, bool padView, bool clearBackground) override;
	bool BeginFrame(bool mainWindow) override { return false; }

	// the frontend's side, once the renderer is made (owned from then on)
	void SetPresent(dk_present* present) { m_present = present; }
	dk_present* GetPresent() const { return m_present; }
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

	// draws (RendererDeko3DDraw.cpp)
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
	// buffer's offset in the cache by stage, each vertex buffer's range and
	// stride, streamout's offsets
	static constexpr uint32 kTexUnits = LATTE_CEMU_GS_TEX_UNIT_BASE + LATTE_NUM_MAX_TEX_UNITS;
	LatteTextureViewDeko3D* m_texUnit[kTexUnits]{};
	uint32 m_ubOffset[3][LATTE_NUM_MAX_UNIFORM_BUFFERS]{};
	struct VertexBuffer
	{
		uint32 offset, size, stride;
	} m_vertexBuffers[DK_BIND_VERTEX_BUFFERS]{};
	sint32 m_soOffset[LATTE_NUM_STREAMOUT_BUFFER]{};
	uint32 m_soMask{};
	CachedFBODeko3D* m_fbo{};
	DkViewport m_viewport{};
	DkScissor m_scissor{};
	dk_binds m_binds{};

private:
	// @size octets of the data ring for this draw, out of the room made
	// for the draw's before its first
	bool AllocData(uint32 size, dk_alloc& out);
	void draw_fillUniformVars(struct LatteDecompilerShader* shader, uint32 stage);
	void draw_bindResources(struct LatteDecompilerShader* shader, uint32 stage);

	bool m_skipSequence{};
	bool m_rasterKill{}; // the sequence only writes streamout
	uint32 m_verticesPerInstance{};
	sint32 m_drawBase[2]{}; // the draw's base vertex and instance, for uf_drawBase
	bool m_ready{};
	dk_device* m_d{};
	dk_buffers m_buffers{};
	bool m_buffersMade{};
	dk_readbacks m_readbacks{};
	dk_texture m_null{};       // a 1x1 texture for units with no view
	uint32 m_nullDescriptor{ ~0u };
	dk_present* m_present{};
	dk_texture m_composite{};
	std::array<int, 10> m_presentArrangement{};
	bool m_framePending{};
	std::vector<uint8> m_upload; // grown only past the largest slice
};
