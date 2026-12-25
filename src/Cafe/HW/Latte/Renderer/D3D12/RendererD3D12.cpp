#include "Cafe/HW/Latte/Renderer/D3D12/RendererD3D12.h"
#include "Cafe/HW/Latte/Renderer/D3D12/LatteTextureD3D12.h"
#include "Cafe/HW/Latte/Renderer/D3D12/RendererShaderD3D12.h"
#include "Cafe/HW/Latte/Renderer/LatteFormatDecoder.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"
#include "Cafe/HW/Latte/Renderer/upscaler.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"

// the upload ring, the shader-visible rings of views and samplers, the CPU
// heaps' views, targets and samplers, the scratch for copies within the
// buffer cache and the index heap's size
static constexpr uint32 kUploadBytes = 64u << 20;
static constexpr uint32 kViewRing = 256u * 1024u;
static constexpr uint32 kSamplerRing = 2048u;
static constexpr uint32 kViews = 64u * 1024u;
static constexpr uint32 kTargets = 16u * 1024u;
static constexpr uint32 kSamplers = D3D12_SAMPLER_CACHE + 16u;
static constexpr uint32 kCacheScratchBytes = 1u << 20;
static constexpr uint32 kIndexHeapBytes = 32u << 20;
// the upscaler's history, in vec4s (Vulkan's)
static constexpr uint32 kMotionHistory = 1u << 21;

RendererD3D12::RendererD3D12(ID3D12Device* device, ID3D12CommandQueue* queue) : Renderer(RendererAPI::D3D12)
{
	m_d = d3d12_device_new(device, queue, kUploadBytes, kViewRing, kSamplerRing, kViews, kTargets, kSamplers);
	if (!m_d)
	{
		cemuLog_log(LogType::Force, "Direct3D 12: the device layer was not made (rings, heaps or the root signature)");
		return;
	}
	char err[256];
	m_copy = d3d12_copy_new(m_d, err, sizeof(err));
	if (!m_copy)
	{
		cemuLog_log(LogType::Force, "Direct3D 12: the copy shaders were not made: {}", err);
		return;
	}
	m_caps = d3d12_format_caps(m_d);
	d3d12_bind_init(&m_binds, m_d);
	d3d12_readback_pool_init(&m_readbacks);
	m_samplers = std::make_unique<d3d12_sampler_cache>();
	d3d12_sampler_cache_init(m_samplers.get(), m_d);
	// the upscaler's motion pass, where the frontend has an upscaler: before
	// the shaders, whose vertex stages get their motion variants as they
	// compile (RendererShaderD3D12). Its history is written by vertex stages.
	if (upscaler_available())
	{
		m_motion = d3d12_motion_new(m_d, kMotionHistory);
		if (m_motion)
			upscaler_set_history(kMotionHistory);
		cemuLog_log(LogType::Force, "Direct3D 12: temporal upscaler {}", m_motion ? "motion vectors on" : "has no motion vector pass");
	}
	RendererShaderD3D12::SetMotion(m_motion != nullptr);
	D3D12Job::Init();
	m_selectedDeviceName = "Direct3D 12";
	m_ready = true;
}

RendererD3D12::~RendererD3D12()
{
	Shutdown();
	if (!m_d)
	{
		m_ready = false;
		return;
	}
	d3d12_texture_free(m_d, &m_composite);
	d3d12_motion_free(m_motion);
	m_motion = nullptr;
	RendererShaderD3D12::SetMotion(false);
	if (m_buffersMade)
	{
		d3d12_buffers_free(&m_buffers);
		m_buffersMade = false;
	}
	d3d12_readback_pool_free(m_d, &m_readbacks);
	if (m_samplers)
		d3d12_sampler_cache_free(m_samplers.get());
	if (m_copy)
	{
		d3d12_copy_free(m_copy);
		m_copy = nullptr;
	}
	d3d12_device_free(m_d);
	m_d = nullptr;
	m_ready = false;
}

void RendererD3D12_DeletePipelines();

// The device stays until the destructor: the texture cache, unloaded after
// this, frees its textures' views and resources through it
void RendererD3D12::Shutdown()
{
	D3D12Job::Shutdown();
	if (m_d)
		RendererD3D12_DeletePipelines();
	if (m_present)
	{
		d3d12_present_free(m_present);
		m_present = nullptr;
	}
}

DXGI_FORMAT RendererD3D12::GetHostFormat(Latte::E_GX2SURFFMT format, bool isDepth, bool* isAlternate) const
{
	latte_format_choice choice;
	latte_format_choose((uint32)format, isDepth ? 1 : 0, m_caps, &choice);
	if (isAlternate)
		*isAlternate = choice.alternate != 0;
	if (choice.unsupported && !isDepth)
		return DXGI_FORMAT_UNKNOWN;
	return dxgi_format_from_vk(choice.vk_format);
}

void RendererD3D12::Flush(bool waitIdle)
{
	// never waits: the queue orders everything after it anyway
	d3d12_device_submit(m_d);
}

void RendererD3D12::NotifyLatteCommandProcessorIdle()
{
	// nothing more to draw for now: what was recorded to the GPU
	d3d12_device_submit(m_d);
}

void RendererD3D12::renderTarget_setViewport(float x, float y, float width, float height, float nearZ, float farZ, bool halfZ)
{
	m_viewport.TopLeftX = x;
	m_viewport.TopLeftY = y;
	m_viewport.Width = width;
	m_viewport.Height = height;
	m_viewport.MinDepth = nearZ;
	m_viewport.MaxDepth = farZ;
}

void RendererD3D12::renderTarget_setScissor(sint32 scissorX, sint32 scissorY, sint32 scissorWidth, sint32 scissorHeight)
{
	m_scissor.left = scissorX;
	m_scissor.top = scissorY;
	m_scissor.right = scissorX + scissorWidth;
	m_scissor.bottom = scissorY + scissorHeight;
}

LatteCachedFBO* RendererD3D12::rendertarget_createCachedFBO(uint64 key)
{
	return new CachedFBOD3D12(key);
}

void RendererD3D12::rendertarget_deleteCachedFBO(LatteCachedFBO* fbo)
{
	// LatteMRT::DeleteCachedFBO deletes it after this
	if (fbo == m_fbo)
		m_fbo = nullptr;
}

void RendererD3D12::rendertarget_bindFramebufferObject(LatteCachedFBO* cfbo)
{
	m_fbo = (CachedFBOD3D12*)cfbo;
}

void* RendererD3D12::texture_acquireTextureUploadBuffer(uint32 size)
{
	if (m_upload.size() < size)
		m_upload.resize(size);
	return m_upload.data();
}

TextureDecoder* RendererD3D12::texture_chooseDecodedFormat(Latte::E_GX2SURFFMT format, bool isDepth, Latte::E_DIM dim, uint32 width, uint32 height)
{
	latte_format_choice choice;
	latte_format_choose((uint32)format, isDepth ? 1 : 0, m_caps, &choice);
	return LatteFormat_Decoder(choice.decoder);
}

void RendererD3D12::texture_clearSlice(LatteTexture* hostTexture, sint32 sliceIndex, sint32 mipIndex)
{
	if (hostTexture->isDepth)
		texture_clearDepthSlice(hostTexture, sliceIndex, mipIndex, true, hostTexture->hasStencil, 0.0f, 0);
	else
		texture_clearColorSlice(hostTexture, sliceIndex, mipIndex, 0.0f, 0.0f, 0.0f, 0.0f);
}

void RendererD3D12::texture_loadSlice(LatteTexture* hostTexture, sint32 width, sint32 height, sint32 depth, void* pixelData,
	sint32 sliceIndex, sint32 mipIndex, uint32 compressedImageSize)
{
	d3d12_texture& t = ((LatteTextureD3D12*)hostTexture)->GetTexture();
	// (a depth texture's planes whole, from the texels as decoded)
	if (!t.resource || height <= 0)
		return;
	const uint32 side = dxgi_format_block_side(t.format);
	const uint32 rows = std::max<uint32>(1, ((uint32)height + side - 1) / side);
	d3d12_texture_upload(m_d, &t, (uint32)mipIndex, (uint32)sliceIndex, pixelData, compressedImageSize / rows, compressedImageSize);
}

void RendererD3D12::texture_clearColorSlice(LatteTexture* hostTexture, sint32 sliceIndex, sint32 mipIndex, float r, float g, float b, float a)
{
	d3d12_texture& t = ((LatteTextureD3D12*)hostTexture)->GetTexture();
	const float rgba[4] = { r, g, b, a };
	if (t.resource && !dxgi_format_is_depth(t.format))
		d3d12_texture_clear_color(m_d, &t, (uint32)mipIndex, (uint32)sliceIndex, rgba);
}

void RendererD3D12::texture_clearDepthSlice(LatteTexture* hostTexture, uint32 sliceIndex, sint32 mipIndex, bool clearDepth,
	bool clearStencil, float depthValue, uint32 stencilValue)
{
	d3d12_texture& t = ((LatteTextureD3D12*)hostTexture)->GetTexture();
	if (t.resource && dxgi_format_is_depth(t.format))
		d3d12_texture_clear_depth(m_d, &t, (uint32)mipIndex, sliceIndex, clearDepth, clearStencil && hostTexture->hasStencil,
			depthValue, (uint8_t)stencilValue);
}

LatteTexture* RendererD3D12::texture_createTextureEx(Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress, Latte::E_GX2SURFFMT format,
	uint32 width, uint32 height, uint32 depth, uint32 pitch, uint32 mipLevels, uint32 swizzle, Latte::E_HWTILEMODE tileMode, bool isDepth)
{
	return new LatteTextureD3D12(this, dim, physAddress, physMipAddress, format, width, height, depth, pitch, mipLevels, swizzle, tileMode, isDepth);
}

void RendererD3D12::texture_setLatteTexture(LatteTextureView* textureView, uint32 textureUnit)
{
	if (textureUnit < kTexUnits)
		m_texUnit[textureUnit] = (LatteTextureViewD3D12*)textureView;
}

void RendererD3D12::texture_copyImageSubData(LatteTexture* src, sint32 srcMip, sint32 effectiveSrcX, sint32 effectiveSrcY, sint32 srcSlice,
	LatteTexture* dst, sint32 dstMip, sint32 effectiveDstX, sint32 effectiveDstY, sint32 dstSlice, sint32 effectiveCopyWidth,
	sint32 effectiveCopyHeight, sint32 srcDepth)
{
	d3d12_texture& s = ((LatteTextureD3D12*)src)->GetTexture();
	d3d12_texture& d = ((LatteTextureD3D12*)dst)->GetTexture();
	if (!s.resource || !d.resource)
		return;
	for (sint32 i = 0; i < std::max(1, srcDepth); i++)
		if (!d3d12_copy_texels(m_copy, &d, dstMip, dstSlice + i, effectiveDstX, effectiveDstY, &s, srcMip, srcSlice + i,
				effectiveSrcX, effectiveSrcY, effectiveCopyWidth, effectiveCopyHeight))
		{
			cemuLog_logDebug(LogType::Force, "Direct3D 12: no copy from format {:04x} to {:04x}", (uint32)src->format, (uint32)dst->format);
			return;
		}
}

LatteTextureReadbackInfo* RendererD3D12::texture_createReadback(LatteTextureView* textureView)
{
	auto* base = (LatteTextureD3D12*)textureView->baseTexture;
	// read as the core reads it back only where the host format is the
	// surface's own, as Vulkan
	if (base->m_isAlternateFormat || base->IsCompressedFormat() || !base->GetTexture().resource)
		return nullptr;
	auto* info = new LatteTextureReadbackInfoD3D12(this, textureView);
	if (!info->Started())
	{
		delete info;
		return nullptr;
	}
	return info;
}

void RendererD3D12::surfaceCopy_copySurfaceWithFormatConversion(LatteTexture* sourceTexture, sint32 srcMip, sint32 srcSlice,
	LatteTexture* destinationTexture, sint32 dstMip, sint32 dstSlice, sint32 width, sint32 height)
{
	d3d12_texture& s = ((LatteTextureD3D12*)sourceTexture)->GetTexture();
	d3d12_texture& d = ((LatteTextureD3D12*)destinationTexture)->GetTexture();
	if (s.resource && d.resource)
		d3d12_copy_surface(m_copy, &d, dstMip, dstSlice, &s, srcMip, srcSlice, width, height);
}

void RendererD3D12::bufferCache_init(const sint32 bufferSize)
{
	if (m_buffersMade)
	{
		d3d12_buffers_free(&m_buffers);
		m_buffersMade = false;
	}
	m_buffersMade = d3d12_buffers_init(&m_buffers, m_d, (uint32)bufferSize, kCacheScratchBytes, LatteStreamout_GetRingBufferSize(), kIndexHeapBytes);
	if (!m_buffersMade)
		cemuLog_log(LogType::Force, "Direct3D 12: the buffer cache ({} MiB) was not made", bufferSize >> 20);
}

void RendererD3D12::bufferCache_upload(uint8* buffer, sint32 size, uint32 bufferOffset)
{
	d3d12_buffers_upload(&m_buffers, buffer, (uint32)size, bufferOffset);
}

void RendererD3D12::bufferCache_copy(uint32 srcOffset, uint32 dstOffset, uint32 size)
{
	d3d12_buffers_copy(&m_buffers, srcOffset, dstOffset, size);
}

void RendererD3D12::bufferCache_copyStreamoutToMainBuffer(uint32 srcOffset, uint32 dstOffset, uint32 size)
{
	d3d12_buffers_copy_streamout(&m_buffers, srcOffset, dstOffset, size);
}

void RendererD3D12::buffer_bindVertexBuffers(std::span<BindBufferParam> bindings)
{
	for (const BindBufferParam& b : bindings)
		if (b.index < D3D12_BIND_VBS && b.bindOffset < m_buffers.cache_size)
			d3d12_bind_vertex_buffer(&m_binds, b.index, m_buffers.cache_gpu + b.bindOffset, m_buffers.cache_size - b.bindOffset, b.stride);
}

void RendererD3D12::buffer_bindUniformBuffer(LatteConst::ShaderType shaderType, uint32 bufferIndex, uint32 offset, uint32 size)
{
	// read from the cache by the shader, from uf_ubBase<N> (in vec4s)
	const uint32 stage = shaderType == LatteConst::ShaderType::Pixel ? 1 : shaderType == LatteConst::ShaderType::Geometry ? 2 : 0;
	if (bufferIndex < LATTE_NUM_MAX_UNIFORM_BUFFERS)
		m_ubOffset[stage][bufferIndex] = offset;
}

RendererShader* RendererD3D12::shader_create(RendererShader::ShaderType type, uint64 baseHash, uint64 auxHash, std::string source,
	bool compileAsync, bool isGfxPackSource)
{
	auto* shader = new RendererShaderD3D12(type, baseHash, auxHash, !isGfxPackSource, isGfxPackSource, std::move(source));
	if (!compileAsync)
		shader->PreponeCompilation(true);
	return shader;
}

void RendererD3D12::streamout_setupXfbBuffer(uint32 bufferIndex, sint32 ringBufferOffset, uint32 rangeAddr, uint32 rangeSize)
{
	if (bufferIndex >= LATTE_NUM_STREAMOUT_BUFFER)
		return;
	m_soOffset[bufferIndex] = ringBufferOffset;
	m_soMask |= 1u << bufferIndex;
}

Renderer::IndexAllocation RendererD3D12::indexData_reserveIndexMemory(uint32 size)
{
	const uint32 offset = d3d12_index_reserve(&m_buffers, size);
	if (offset == ~0u)
	{
		cemuLog_log(LogType::Force, "Direct3D 12: the index heap has no room for {} octets", size);
		return { nullptr, nullptr };
	}
	// the offset, one up so that none is a null pointer; the core writes
	// the indices where the GPU reads them (an upload heap's mapped buffer)
	return { d3d12_index_memory(&m_buffers, offset), (void*)((uintptr_t)offset + 1) };
}

void RendererD3D12::indexData_releaseIndexMemory(IndexAllocation& allocation)
{
	if (allocation.rendererInternal)
		d3d12_index_release(&m_buffers, (uint32)((uintptr_t)allocation.rendererInternal - 1));
	allocation = { nullptr, nullptr };
}

LatteQueryObject* RendererD3D12::occlusionQuery_create()
{
	// the heap used up: a query that counts nothing (~0), as the core
	// cannot be told none
	return new LatteQueryObjectD3D12(this, d3d12_query_acquire(&m_buffers));
}

void RendererD3D12::occlusionQuery_destroy(LatteQueryObject* queryObj)
{
	auto* q = (LatteQueryObjectD3D12*)queryObj;
	if (q->GetQuery() != ~0u)
		d3d12_query_release(&m_buffers, q->GetQuery());
	delete q;
}

void RendererD3D12::occlusionQuery_flush()
{
	d3d12_device_submit(m_d);
}
