#include "Cafe/HW/Latte/Renderer/Deko3D/RendererDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/LatteTextureDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/RendererShaderDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_format.h"
#include "Cafe/HW/Latte/Renderer/LatteFormatDecoder.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"

// The device's rings and heaps, made with the renderer: commands, the data
// the GPU reads once, image memory, shader code, descriptors; then the
// readback block and the index heap
static dk_device_config DeviceConfig()
{
	dk_device_config c{};
	c.cmd_bytes = 16u << 20;
	c.data_bytes = 32u << 20;
	c.image_bytes = 512u << 20;
	c.code_bytes = 32u << 20;
	c.images = 16384;
	c.samplers = 4096;
	return c;
}
static constexpr uint32 kReadbackBytes = 32u << 20;
static constexpr uint32 kIndexHeapBytes = 32u << 20;

RendererDeko3D::RendererDeko3D(DkDevice device) : Renderer(RendererAPI::Deko3D)
{
	const dk_device_config config = DeviceConfig();
	m_d = dk_device_new(device, &config);
	if (!m_d)
	{
		cemuLog_log(LogType::Force, "deko3d: the queue, rings and heaps were not made on the frontend's device");
		return;
	}
	if (!dk_readbacks_init(m_d, &m_readbacks, kReadbackBytes))
	{
		cemuLog_log(LogType::Force, "deko3d: the readback block was not made");
		return;
	}
	// what a unit with no view reads: a 1x1 texture, cleared
	if (dk_texture_make(m_d, &m_null, DK_DIM_2D, DkImageFormat_RGBA8_Unorm, 1, 1, 1, 1))
	{
		static const float zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		DkImageView view;
		dk_texture_clear_color(m_d, &m_null, 0, 0, zero);
		dk_texture_view(&m_null, &view, DK_DIM_2D, DkImageFormat_None, 0, 1, 0, 1, false);
		m_nullDescriptor = dk_image_descriptor(m_d, &view);
	}
	dk_bind_init(&m_binds, m_d);
	RendererShaderDeko3D::Init();
	m_selectedDeviceName = "deko3d";
	m_ready = true;
}

RendererDeko3D::~RendererDeko3D()
{
	Shutdown();
	if (m_present)
	{
		dk_present_free(m_present);
		m_present = nullptr;
	}
	if (m_d)
	{
		dk_texture_free(m_d, &m_composite);
		dk_texture_free(m_d, &m_null);
		if (m_nullDescriptor != ~0u)
			dk_image_descriptor_release(m_d, m_nullDescriptor);
		m_nullDescriptor = ~0u;
		// what the GPU still does with them done first (teardown)
		dk_device_submit(m_d);
		dk_device_wait(m_d, dk_device_retire(m_d));
	}
	if (m_buffersMade)
	{
		dk_buffers_free(&m_buffers);
		m_buffersMade = false;
	}
	dk_readbacks_free(&m_readbacks);
	if (m_d)
	{
		dk_device_free(m_d);
		m_d = nullptr;
	}
	m_ready = false;
}

void RendererDeko3D_DeleteRectShaders();

// The device stays until the destructor: the texture cache, unloaded after
// this, frees its textures' memory through it
void RendererDeko3D::Shutdown()
{
	RendererShaderDeko3D::Shutdown();
	RendererDeko3D_DeleteRectShaders();
}

DkImageFormat RendererDeko3D::GetHostFormat(Latte::E_GX2SURFFMT format, bool isDepth, bool* isAlternate) const
{
	latte_format_choice choice;
	latte_format_choose((uint32)format, isDepth ? 1 : 0, dk_format_caps(), &choice);
	if (isAlternate)
		*isAlternate = choice.alternate != 0;
	if (choice.unsupported && !isDepth)
		return DkImageFormat_None;
	return dk_format_from_vk(choice.vk_format);
}

void RendererDeko3D::Flush(bool waitIdle)
{
	// never waits: the GPU orders everything after it anyway
	dk_device_submit(m_d);
}

void RendererDeko3D::NotifyLatteCommandProcessorIdle()
{
	// nothing more to draw for now: what was recorded goes to the GPU
	dk_device_submit(m_d);
}

void RendererDeko3D::renderTarget_setViewport(float x, float y, float width, float height, float nearZ, float farZ, bool halfZ)
{
	// the decompiler's clip space is y up and the targets' rows count down
	// from the top, as the device has them (its origin is the upper left)
	// (its members by place: deko3d's names for the depth range are
	// macros on some compilers)
	m_viewport = DkViewport{ x, y, width, height, nearZ, farZ };
}

void RendererDeko3D::renderTarget_setScissor(sint32 scissorX, sint32 scissorY, sint32 scissorWidth, sint32 scissorHeight)
{
	m_scissor.x = (uint32)std::max(0, scissorX);
	m_scissor.y = (uint32)std::max(0, scissorY);
	m_scissor.width = (uint32)std::max(0, scissorWidth);
	m_scissor.height = (uint32)std::max(0, scissorHeight);
}

LatteCachedFBO* RendererDeko3D::rendertarget_createCachedFBO(uint64 key)
{
	return new CachedFBODeko3D(key);
}

void RendererDeko3D::rendertarget_deleteCachedFBO(LatteCachedFBO* fbo)
{
	// LatteMRT::DeleteCachedFBO deletes it after this
	if (fbo == m_fbo)
		m_fbo = nullptr;
}

void RendererDeko3D::rendertarget_bindFramebufferObject(LatteCachedFBO* cfbo)
{
	m_fbo = (CachedFBODeko3D*)cfbo;
}

void* RendererDeko3D::texture_acquireTextureUploadBuffer(uint32 size)
{
	if (m_upload.size() < size)
		m_upload.resize(size);
	return m_upload.data();
}

TextureDecoder* RendererDeko3D::texture_chooseDecodedFormat(Latte::E_GX2SURFFMT format, bool isDepth, Latte::E_DIM dim, uint32 width, uint32 height)
{
	latte_format_choice choice;
	latte_format_choose((uint32)format, isDepth ? 1 : 0, dk_format_caps(), &choice);
	return LatteFormat_Decoder(choice.decoder);
}

void RendererDeko3D::texture_clearSlice(LatteTexture* hostTexture, sint32 sliceIndex, sint32 mipIndex)
{
	if (hostTexture->isDepth)
		texture_clearDepthSlice(hostTexture, sliceIndex, mipIndex, true, hostTexture->hasStencil, 0.0f, 0);
	else
		texture_clearColorSlice(hostTexture, sliceIndex, mipIndex, 0.0f, 0.0f, 0.0f, 0.0f);
}

void RendererDeko3D::texture_loadSlice(LatteTexture* hostTexture, sint32 width, sint32 height, sint32 depth, void* pixelData,
	sint32 sliceIndex, sint32 mipIndex, uint32 compressedImageSize)
{
	dk_texture& t = ((LatteTextureDeko3D*)hostTexture)->GetTexture();
	if (!t.made || height <= 0 || !compressedImageSize)
		return;
	const uint32 side = dk_format_block_side(t.format);
	const uint32 rows = std::max<uint32>(1, ((uint32)height + side - 1) / side);
	if (!dk_texture_upload(m_d, &t, (uint32)mipIndex, (uint32)sliceIndex, pixelData, compressedImageSize / rows, compressedImageSize))
		cemuLog_logOnce(LogType::Force, "deko3d: a texture slice was not uploaded (larger than a quarter of the data ring)");
}

void RendererDeko3D::texture_clearColorSlice(LatteTexture* hostTexture, sint32 sliceIndex, sint32 mipIndex, float r, float g, float b, float a)
{
	dk_texture& t = ((LatteTextureDeko3D*)hostTexture)->GetTexture();
	const float rgba[4] = { r, g, b, a };
	dk_texture_clear_color(m_d, &t, (uint32)mipIndex, (uint32)sliceIndex, rgba);
}

void RendererDeko3D::texture_clearDepthSlice(LatteTexture* hostTexture, uint32 sliceIndex, sint32 mipIndex, bool clearDepth,
	bool clearStencil, float depthValue, uint32 stencilValue)
{
	dk_texture& t = ((LatteTextureDeko3D*)hostTexture)->GetTexture();
	dk_texture_clear_depth(m_d, &t, (uint32)mipIndex, sliceIndex, clearDepth, clearStencil && hostTexture->hasStencil,
		depthValue, (uint8_t)stencilValue);
}

LatteTexture* RendererDeko3D::texture_createTextureEx(Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress, Latte::E_GX2SURFFMT format,
	uint32 width, uint32 height, uint32 depth, uint32 pitch, uint32 mipLevels, uint32 swizzle, Latte::E_HWTILEMODE tileMode, bool isDepth)
{
	return new LatteTextureDeko3D(this, dim, physAddress, physMipAddress, format, width, height, depth, pitch, mipLevels, swizzle, tileMode, isDepth);
}

void RendererDeko3D::texture_setLatteTexture(LatteTextureView* textureView, uint32 textureUnit)
{
	if (textureUnit < kTexUnits)
		m_texUnit[textureUnit] = (LatteTextureViewDeko3D*)textureView;
}

void RendererDeko3D::texture_copyImageSubData(LatteTexture* src, sint32 srcMip, sint32 effectiveSrcX, sint32 effectiveSrcY, sint32 srcSlice,
	LatteTexture* dst, sint32 dstMip, sint32 effectiveDstX, sint32 effectiveDstY, sint32 dstSlice, sint32 effectiveCopyWidth,
	sint32 effectiveCopyHeight, sint32 srcDepth)
{
	dk_texture& s = ((LatteTextureDeko3D*)src)->GetTexture();
	dk_texture& d = ((LatteTextureDeko3D*)dst)->GetTexture();
	if (!s.made || !d.made || effectiveCopyWidth <= 0 || effectiveCopyHeight <= 0)
		return;
	for (sint32 i = 0; i < std::max(1, srcDepth); i++)
		if (!dk_texture_copy(m_d, &d, (uint32)dstMip, (uint32)(dstSlice + i), (uint32)effectiveDstX, (uint32)effectiveDstY, &s,
				(uint32)srcMip, (uint32)(srcSlice + i), (uint32)effectiveSrcX, (uint32)effectiveSrcY, (uint32)effectiveCopyWidth,
				(uint32)effectiveCopyHeight))
		{
			cemuLog_logDebug(LogType::Force, "deko3d: no copy from format {:04x} to {:04x}", (uint32)src->format, (uint32)dst->format);
			return;
		}
}

LatteTextureReadbackInfo* RendererDeko3D::texture_createReadback(LatteTextureView* textureView)
{
	auto* base = (LatteTextureDeko3D*)textureView->baseTexture;
	// read as the core reads it back only where the host format is the
	// surface's own, as Vulkan
	if (base->m_isAlternateFormat || base->IsCompressedFormat() || !base->GetTexture().made)
		return nullptr;
	auto* info = new LatteTextureReadbackInfoDeko3D(this, textureView);
	if (!info->Started())
	{
		delete info;
		return nullptr;
	}
	return info;
}

void RendererDeko3D::surfaceCopy_copySurfaceWithFormatConversion(LatteTexture* sourceTexture, sint32 srcMip, sint32 srcSlice,
	LatteTexture* destinationTexture, sint32 dstMip, sint32 dstSlice, sint32 width, sint32 height)
{
	dk_texture& s = ((LatteTextureDeko3D*)sourceTexture)->GetTexture();
	dk_texture& d = ((LatteTextureDeko3D*)destinationTexture)->GetTexture();
	if (!s.made || !d.made || width <= 0 || height <= 0)
		return;
	// texels of a size, raw; depth to colour and back is not copied yet
	if (!dk_texture_copy(m_d, &d, (uint32)dstMip, (uint32)dstSlice, 0, 0, &s, (uint32)srcMip, (uint32)srcSlice, 0, 0,
			std::min<uint32>((uint32)width, dk_texture_mip_width(&d, (uint32)dstMip)),
			std::min<uint32>((uint32)height, dk_texture_mip_height(&d, (uint32)dstMip))))
		cemuLog_logOnce(LogType::Force, "deko3d: a surface copy between formats of other sizes (depth to colour) is not made");
}

void RendererDeko3D::bufferCache_init(const sint32 bufferSize)
{
	if (m_buffersMade)
	{
		dk_buffers_free(&m_buffers);
		m_buffersMade = false;
	}
	m_buffersMade = dk_buffers_init(&m_buffers, m_d, (uint32)bufferSize, LatteStreamout_GetRingBufferSize(), kIndexHeapBytes);
	if (!m_buffersMade)
		cemuLog_log(LogType::Force, "deko3d: the buffer cache ({} MiB) was not made", bufferSize >> 20);
}

void RendererDeko3D::bufferCache_upload(uint8* buffer, sint32 size, uint32 bufferOffset)
{
	if (m_buffersMade && size > 0)
		dk_buffers_upload(&m_buffers, buffer, (uint32)size, bufferOffset);
}

void RendererDeko3D::bufferCache_copy(uint32 srcOffset, uint32 dstOffset, uint32 size)
{
	if (m_buffersMade)
		dk_buffers_copy(&m_buffers, srcOffset, dstOffset, size);
}

void RendererDeko3D::bufferCache_copyStreamoutToMainBuffer(uint32 srcOffset, uint32 dstOffset, uint32 size)
{
	if (m_buffersMade)
		dk_buffers_copy_streamout(&m_buffers, srcOffset, dstOffset, size);
}

void RendererDeko3D::buffer_bindVertexBuffers(std::span<BindBufferParam> bindings)
{
	for (const BindBufferParam& b : bindings)
		if (b.index < DK_BIND_VERTEX_BUFFERS)
			m_vertexBuffers[b.index] = { b.bindOffset, b.bindSize, b.stride };
}

void RendererDeko3D::buffer_bindUniformBuffer(LatteConst::ShaderType shaderType, uint32 bufferIndex, uint32 offset, uint32 size)
{
	// read from the cache by the shader, from uf_ubBase<N> (in vec4s)
	const uint32 stage = shaderType == LatteConst::ShaderType::Pixel ? 1 : shaderType == LatteConst::ShaderType::Geometry ? 2 : 0;
	if (bufferIndex < LATTE_NUM_MAX_UNIFORM_BUFFERS)
		m_ubOffset[stage][bufferIndex] = offset;
}

RendererShader* RendererDeko3D::shader_create(RendererShader::ShaderType type, uint64 baseHash, uint64 auxHash, std::string source,
	bool compileAsync, bool isGfxPackSource)
{
	auto* shader = new RendererShaderDeko3D(m_d, type, baseHash, auxHash, !isGfxPackSource, isGfxPackSource, std::move(source));
	if (!compileAsync)
		shader->PreponeCompilation(true);
	return shader;
}

void RendererDeko3D::streamout_setupXfbBuffer(uint32 bufferIndex, sint32 ringBufferOffset, uint32 rangeAddr, uint32 rangeSize)
{
	if (bufferIndex >= LATTE_NUM_STREAMOUT_BUFFER)
		return;
	m_soOffset[bufferIndex] = ringBufferOffset;
	m_soMask |= 1u << bufferIndex;
}

void RendererDeko3D::streamout_rendererFinishDrawcall()
{
	m_soMask = 0;
}

Renderer::IndexAllocation RendererDeko3D::indexData_reserveIndexMemory(uint32 size)
{
	const uint32 offset = m_buffersMade ? dk_index_reserve(&m_buffers, size) : ~0u;
	if (offset == ~0u)
	{
		cemuLog_log(LogType::Force, "deko3d: the index heap has no room for {} octets", size);
		return { nullptr, nullptr };
	}
	// the offset, one up so that none is a null pointer: the core writes
	// the indices where the GPU reads them
	return { dk_index_memory(&m_buffers, offset), (void*)((uintptr_t)offset + 1) };
}

void RendererDeko3D::indexData_releaseIndexMemory(IndexAllocation& allocation)
{
	if (allocation.rendererInternal)
		dk_index_release(&m_buffers, (uint32)((uintptr_t)allocation.rendererInternal - 1));
	allocation = { nullptr, nullptr };
}

LatteQueryObject* RendererDeko3D::occlusionQuery_create()
{
	// the pool used up: a query that counts nothing (~0), as the core
	// cannot be told none
	return new LatteQueryObjectDeko3D(this, m_buffersMade ? dk_query_acquire(&m_buffers) : ~0u);
}

void RendererDeko3D::occlusionQuery_destroy(LatteQueryObject* queryObj)
{
	auto* q = (LatteQueryObjectDeko3D*)queryObj;
	if (q->GetQuery() != ~0u)
		dk_query_release(&m_buffers, q->GetQuery());
	delete q;
}

void RendererDeko3D::occlusionQuery_flush()
{
	dk_device_submit(m_d);
}
