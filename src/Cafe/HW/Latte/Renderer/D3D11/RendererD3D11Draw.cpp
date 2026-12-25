#include "Cafe/HW/Latte/Renderer/D3D11/RendererD3D11.h"
#include "Cafe/HW/Latte/Renderer/D3D11/LatteTextureD3D11.h"
#include "Cafe/HW/Latte/Renderer/D3D11/RendererShaderD3D11.h"
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_state.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/VulkanPipelineKey.h"
#include "Cafe/HW/Latte/Renderer/RendererCore.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteShader.h"
#include "Cafe/HW/Latte/Core/LatteIndices.h"
#include "Cafe/HW/Latte/Core/LatteCachedFBO.h"
#include "Cafe/HW/Latte/Core/FetchShader.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "util/helpers/SharedByKey.h"
#include "Cafe/HW/Latte/Renderer/d3d_uniforms.h"
#include "util/helpers/ThreadOwned.h"

// A draw, from the registers and what the core set (textures, buffers,
// framebuffer, viewport): Vulkan's reading of the registers
// (VulkanPipelineKey_*) translated by d3d11_state into state objects, which
// d3d11_device makes the first time each description is seen; everything
// bound through d3d11_bind, which gives the context only what differs. A
// draw whose shaders the compile threads have not finished is skipped, as
// one the GPU thread would otherwise wait on.

extern bool hasValidFramebufferAttached;

// a stage's uniform var block, the GPU thread's
static float s_uniformData[3][512 * 4];

// The emulation geometry stages (rectsEmulationGS_writeSource,
// pointsEmulationGS_writeSource), one for each source, made on the compile
// threads: the GPU thread writes a draw's source into a recycled string and
// finds its stage by it
static SharedByKey<RendererShaderD3D11, 256> s_rectGS;

static uint64 RectGSHash(std::string_view src, uint64 h, uint64 mul)
{
	for (unsigned char c : src)
		h = (h ^ c) * mul;
	return h ^ (h >> 31);
}

// The emulation geometry stage of the source the thread's recycled string
// holds once @write has written it (moved into the stage made, or given
// back again, as Vulkan's rectsEmulationGS_generate)
template<typename F>
static RendererShaderD3D11* EmulationGS(d3d11_device* d, F write)
{
	thread_local std::string* t_src;
	std::string& src = ThreadOwned(t_src);
	LatteDecompiler_SourceBuffers().Take(src);
	write(src);
	const uint64 key = RectGSHash(src, 0xcbf29ce484222325ull, 0x100000001b3ull) | 1;
	const uint64 check = RectGSHash(src, 0x9E3779B97F4A7C15ull, 0xff51afd7ed558ccdull);
	bool made = false;
	RendererShaderD3D11* shader = s_rectGS.Get(key, check, [&] {
		made = true;
		return new RendererShaderD3D11(d, RendererShader::ShaderType::kGeometry, 0, 0, false, false, std::move(src));
	});
	if (!made)
		LatteDecompiler_SourceBuffers().Give(src);
	return shader;
}

static RendererShaderD3D11* RectGS(d3d11_device* d, LatteDecompilerShader* vs, const LatteContextRegister& lcr)
{
	return EmulationGS(d, [&](std::string& src) { rectsEmulationGS_writeSource(src, vs, lcr); });
}

// a point's square (points_gs.h) in a viewport of @width x @height
static RendererShaderD3D11* PointGS(d3d11_device* d, LatteDecompilerShader* vs, const LatteContextRegister& lcr, float width, float height)
{
	return EmulationGS(d, [&](std::string& src) { pointsEmulationGS_writeSource(src, vs, lcr, width, height); });
}

void RendererD3D11_DeleteRectShaders()
{
	s_rectGS.Clear([](RendererShaderD3D11* shader) { delete shader; });
}

static enum d3d11_stage StageOf(LatteConst::ShaderType t)
{
	return t == LatteConst::ShaderType::Pixel ? D3D11_STAGE_PIXEL :
		t == LatteConst::ShaderType::Geometry ? D3D11_STAGE_GEOMETRY : D3D11_STAGE_VERTEX;
}

static uint32 TexUnitBase(LatteConst::ShaderType t)
{
	return t == LatteConst::ShaderType::Pixel ? LATTE_CEMU_PS_TEX_UNIT_BASE :
		t == LatteConst::ShaderType::Geometry ? LATTE_CEMU_GS_TEX_UNIT_BASE : LATTE_CEMU_VS_TEX_UNIT_BASE;
}

static uint32 TexResourceBase(LatteConst::ShaderType t)
{
	return t == LatteConst::ShaderType::Pixel ? Latte::REGADDR::SQ_TEX_RESOURCE_WORD0_N_PS :
		t == LatteConst::ShaderType::Geometry ? Latte::REGADDR::SQ_TEX_RESOURCE_WORD0_N_GS : Latte::REGADDR::SQ_TEX_RESOURCE_WORD0_N_VS;
}

// the shader's Direct3D stage once compiled, nullptr while it is not (or
// where rslc or Direct3D refused it)
static ID3D11DeviceChild* CompiledStage(LatteDecompilerShader* shader)
{
	if (!shader || shader->hasError || !shader->shader)
		return nullptr;
	auto* s = (RendererShaderD3D11*)shader->shader;
	if (!s->IsCompiled())
		return nullptr;
	return s->GetShader().shader;
}

// the targets the sequence drew into marked written, as the other
// renderers mark them: the texture cache then copies them into what
// overlaps them (a target the scissor made shorter into the whole surface)
// and reads them back where the title reads them
void RendererD3D11::draw_endSequence()
{
	if (LatteSHRC_GetActivePixelShader())
		LatteRenderTarget_trackUpdates();
}

void RendererD3D11::draw_beginSequence()
{
	m_skipSequence = false;
	const bool streamoutEnable = LatteGPUState.contextRegister[mmVGT_STRMOUT_EN] != 0;
	LatteSHRC_UpdateActiveShaders();
	if (LatteGPUState.activeShaderHasError)
	{
		m_skipSequence = true;
		return;
	}
	LatteGPUState.requiresTextureBarrier = false;
	while (true)
	{
		LatteGPUState.repeatTextureInitialization = false;
		if (!LatteMRT::UpdateCurrentFBO() || (!hasValidFramebufferAttached && !streamoutEnable))
		{
			m_skipSequence = true;
			return;
		}
		LatteTexture_updateTextures();
		if (!LatteGPUState.repeatTextureInitialization)
			break;
	}
	LatteMRT::ApplyCurrentState();
	LatteRenderTarget_updateViewport();
	LatteRenderTarget_updateScissorBox();
	bool rasterizerEnable = !LatteGPUState.contextNew.PA_CL_CLIP_CNTL.get_DX_RASTERIZATION_KILL();
	if (!LatteGPUState.contextNew.PA_CL_VTE_CNTL.get_VPORT_X_OFFSET_ENA())
		rasterizerEnable = true;
	// a sequence that only writes streamout draws nothing to its targets
	m_rasterKill = !rasterizerEnable;
	if (!rasterizerEnable && !streamoutEnable)
		m_skipSequence = true;
}

void RendererD3D11::draw_fillUniformVars(LatteDecompilerShader* shader, uint32 stage)
{
	const auto& lcr = LatteGPUState.contextNew;
	float* buf = s_uniformData[stage];
	auto at = [buf](sint32 loc) { return buf + loc / 4; };
	for (auto& entry : shader->uniform.list_ufTexRescale)
	{
		float* xyScale = LatteTexture_getEffectiveTextureScale(shader->shaderType, entry.texUnit);
		memcpy(entry.currentValue, xyScale, sizeof(float) * 2);
		memcpy(at(entry.uniformLocation), xyScale, sizeof(float) * 2);
	}
	if (shader->uniform.loc_alphaTestRef >= 0)
		*at(shader->uniform.loc_alphaTestRef) = lcr.SX_ALPHA_REF.get_ALPHA_TEST_REF();
	if (shader->uniform.loc_pointSize >= 0)
	{
		float pointWidth = (float)lcr.PA_SU_POINT_SIZE.get_WIDTH() / 8.0f;
		*at(shader->uniform.loc_pointSize) = pointWidth == 0.0f ? 1.0f / 8.0f : pointWidth;
	}
	if (shader->uniform.loc_remapped >= 0)
		LatteBufferCache_LoadRemappedUniforms(shader, at(shader->uniform.loc_remapped), true, (1 << LATTE_NUM_MAX_UNIFORM_BUFFERS) - 1);
	if (shader->uniform.loc_uniformRegister >= 0)
	{
		const sint32 aluConst = shader->shaderType == LatteConst::ShaderType::Vertex ? 0x400 : 0;
		memcpy(at(shader->uniform.loc_uniformRegister), LatteGPUState.contextRegister + mmSQ_ALU_CONSTANT0_0 + aluConst,
			shader->uniform.count_uniformRegister * 16);
	}
	if (shader->uniform.loc_windowSpaceToClipSpaceTransform >= 0)
	{
		sint32 w, h;
		LatteRenderTarget_GetCurrentVirtualViewportSize(&w, &h);
		float* v = at(shader->uniform.loc_windowSpaceToClipSpaceTransform);
		v[0] = 2.0f / (float)w;
		v[1] = 2.0f / (float)h;
	}
	if (shader->uniform.loc_fragCoordScale >= 0)
		LatteMRT::GetCurrentFragCoordScale(at(shader->uniform.loc_fragCoordScale));
	if (shader->uniform.loc_verticesPerInstance >= 0)
	{
		*(sint32*)at(shader->uniform.loc_verticesPerInstance) = (sint32)m_verticesPerInstance;
		// where each streamout buffer is written in the storage buffer
		for (sint32 b = 0; b < LATTE_NUM_STREAMOUT_BUFFER; b++)
			if (shader->uniform.loc_streamoutBufferBase[b] >= 0)
				*(uint32*)at(shader->uniform.loc_streamoutBufferBase[b]) = (uint32)m_soOffset[b];
	}
	// Direct3D's own: each sampled unit's swizzle (its view has none), each
	// uniform buffer's base in the cache in vec4s
	const uint32 unitBase = TexUnitBase(shader->shaderType), resBase = TexResourceBase(shader->shaderType);
	for (sint32 u = 0; u < LATTE_NUM_MAX_TEX_UNITS; u++)
	{
		if (shader->uniform.loc_texSwizzle[u] < 0)
			continue;
		LatteTextureViewD3D11* view = m_texUnit[unitBase + u];
		const uint32 word4 = LatteGPUState.contextRegister[resBase + u * 7 + 4];
		// and its sampler's clamp, for an integer texture's fetch
		const uint32 sampler = shader->textureUnitSamplerAssignment[u];
		const bool hasSampler = sampler != LATTE_DECOMPILER_SAMPLER_NONE;
		const uint32 w0 = hasSampler ? LatteGPUState.contextNew.SQ_TEX_SAMPLER[sampler + (shader->shaderType == LatteConst::ShaderType::Vertex ? Latte::SAMPLER_BASE_INDEX_VERTEX
			: shader->shaderType == LatteConst::ShaderType::Geometry ? Latte::SAMPLER_BASE_INDEX_GEOMETRY : Latte::SAMPLER_BASE_INDEX_PIXEL)].WORD0.getRawValue() : 0;
		*(uint32*)at(shader->uniform.loc_texSwizzle[u]) = d3d_uniform_swizzle(view != nullptr, view ? (uint32)view->format : 0, word4, hasSampler, w0);
	}
	for (sint32 b = 0; b < LATTE_NUM_MAX_UNIFORM_BUFFERS; b++)
		if (shader->uniform.loc_ubBase[b] >= 0)
			*(sint32*)at(shader->uniform.loc_ubBase[b]) = (sint32)(m_ubOffset[stage][b] / 16);
	// the draw's base vertex and instance, which Direct3D's ids do not count in
	if (shader->uniform.loc_drawBase >= 0)
		memcpy(at(shader->uniform.loc_drawBase), m_drawBase, sizeof(m_drawBase));
	// to the constant ring, bound at the block's cb (cb0, uniformVarsFirst)
	const uint32 size = std::min<uint32>(shader->uniform.uniformRangeSize, sizeof(s_uniformData[0]));
	ID3D11Buffer* ring = nullptr;
	uint32_t offset = 0;
	const sint32 slot = shader->resourceMapping.uniformVarsBufferBindingPoint;
	if (size && slot >= 0 && slot < D3D11_BIND_CBS && d3d11_ring_write(m_d, D3D11_RING_CONSTANTS, buf, size, 256, &ring, &offset))
		d3d11_bind_constants(&m_binds, StageOf(shader->shaderType), (unsigned)slot, ring, offset / 16, ((size + 255) / 256) * 16);
}

void RendererD3D11::draw_bindResources(LatteDecompilerShader* shader)
{
	const auto& lcr = LatteGPUState.contextNew;
	const enum d3d11_stage stage = StageOf(shader->shaderType);
	const uint32 unitBase = TexUnitBase(shader->shaderType);
	const sint32 count = shader->resourceMapping.getTextureCount();
	const sint32 first = shader->resourceMapping.getTextureBaseBindingPoint();
	for (sint32 i = 0; i < count; i++)
	{
		const sint32 slot = first + i;
		const sint32 unit = shader->resourceMapping.getRelativeTextureUnitFromRelativeBindingPoint(i);
		if (slot < 0 || slot >= D3D11_BIND_SAMPLERS || unit < 0)
		{
			cemuLog_logOnce(LogType::Force, "Direct3D 11: a texture past sampler slot 15 is not bound");
			continue;
		}
		LatteTextureViewD3D11* view = m_texUnit[unitBase + unit];
		const Latte::E_DIM dim = shader->textureUnitDim[unit];
		// a view of another dimension than the shader's reads as none, as Vulkan
		if (view && ((dim == Latte::E_DIM::DIM_1D && view->dim != Latte::E_DIM::DIM_1D) ||
			(dim == Latte::E_DIM::DIM_2D && view->dim != Latte::E_DIM::DIM_2D && view->dim != Latte::E_DIM::DIM_2D_MSAA)))
			view = nullptr;
		ID3D11ShaderResourceView* srv = view ? view->GetSRV() : nullptr;
		d3d11_bind_texture(&m_binds, stage, (unsigned)slot, srv, srv ? view->GetBase()->GetTexture().resource : nullptr);
		// its sampler, from the registers as Vulkan reads them
		VkSamplerCreateInfo info{};
		info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		float border[4];
		sint32 relativeBias = 0, bias = VULKAN_SAMPLER_NO_LOD_BIAS, aniso = -1;
		if (view)
		{
			const auto& ow = view->baseTexture->overwriteInfo;
			relativeBias = ow.hasRelativeLodBias ? ow.relativeLodBias : 0;
			bias = ow.hasLodBias ? ow.lodBias : VULKAN_SAMPLER_NO_LOD_BIAS;
			aniso = ow.anisotropicLevel;
		}
		VulkanPipelineKey_Sampler(lcr, *shader, (uint32)unit, relativeBias, bias, aniso, true, info, border);
		D3D11_SAMPLER_DESC desc;
		d3d11_sampler_desc(&desc, &info, border);
		d3d11_bind_sampler(&m_binds, stage, (unsigned)slot, d3d11_sampler(m_d, &desc));
	}
	// streamout's storage buffer, where this stage writes it
	const sint32 tf = shader->resourceMapping.tfStorageBindingPoint;
	if (tf >= 0 && m_soMask)
		d3d11_bind_storage(&m_binds, (unsigned)tf, m_buffers.streamout_uav);
	// uniform buffers read whole from the cache (uniformBuffersFromCache)
	for (sint32 b = 0; b < LATTE_NUM_MAX_UNIFORM_BUFFERS; b++)
	{
		const sint32 slot = shader->resourceMapping.uniformBuffersBindingPoint[b];
		if (slot < 0)
			continue;
		if (slot >= D3D11_BIND_SRVS)
		{
			cemuLog_logOnce(LogType::Force, "Direct3D 11: a uniform buffer past shader view slot 31 is not bound");
			continue;
		}
		d3d11_bind_texture(&m_binds, stage, (unsigned)slot, m_buffers.cache_srv, (ID3D11Resource*)m_buffers.cache);
	}
}

void RendererD3D11::draw_execute(uint32 baseVertex, uint32 baseInstance, uint32 instanceCount, uint32 count, MPTR indexDataMPTR,
	Latte::LATTE_VGT_DMA_INDEX_TYPE::E_INDEX_TYPE indexType, const LatteDrawcallContext& drawcallContext)
{
	if (m_skipSequence || !m_buffersMade)
		return;
	EnsureContext();
	auto& lcr = LatteGPUState.contextNew;
	if (lcr.GetSpecialStateValues()[8] != 0)
	{
		LatteDraw_handleSpecialState8_clearAsDepth();
		return;
	}
	if (lcr.GetSpecialStateValues()[5] != 0)
	{
		// the depth buffer's into the colour buffer, as Vulkan
		LatteMRT::UpdateCurrentFBO();
		LatteRenderTarget_updateViewport();
		LatteTextureView* colorBuffer = LatteMRT::GetColorAttachment(0);
		LatteTextureView* depthBuffer = LatteMRT::GetDepthAttachment();
		sint32 w, h;
		LatteMRT::GetVirtualViewportDimensions(w, h);
		if (colorBuffer && depthBuffer)
			surfaceCopy_copySurfaceWithFormatConversion(depthBuffer->baseTexture, depthBuffer->firstMip, depthBuffer->firstSlice,
				colorBuffer->baseTexture, colorBuffer->firstMip, colorBuffer->firstSlice, w, h);
		return;
	}
	const LattePrimitiveMode mode = lcr.VGT_PRIMITIVE_TYPE.get_PRIMITIVE_MODE();
	const bool rects = mode == Latte::LATTE_VGT_PRIMITIVE_TYPE::E_PRIMITIVE_TYPE::RECTS;
	const bool points = mode == Latte::LATTE_VGT_PRIMITIVE_TYPE::E_PRIMITIVE_TYPE::POINTS;
	const VulkanInputAssembly ia = VulkanPipelineKey_InputAssembly(mode);
	if (!ia.supported)
		return;

	LatteDecompilerShader* vs = LatteSHRC_GetActiveVertexShader();
	LatteDecompilerShader* gs = LatteSHRC_GetActiveGeometryShader();
	LatteDecompilerShader* ps = LatteSHRC_GetActivePixelShader();
	const LatteFetchShader* fetchShader = LatteSHRC_GetActiveFetchShader();
	// not compiled yet: the draw is skipped rather than waited for
	ID3D11DeviceChild* vsStage = CompiledStage(vs);
	ID3D11DeviceChild* gsStage = gs ? CompiledStage(gs) : nullptr;
	ID3D11DeviceChild* psStage = ps ? CompiledStage(ps) : nullptr;
	if (!vsStage || !fetchShader || (gs && !gsStage) || (ps && !psStage))
		return;
	// rects: two triangles of three corners, by the emulation geometry shader
	if (rects)
	{
		if (gs)
		{
			cemuLog_logOnce(LogType::Force, "Direct3D 11: rectangles with a geometry shader of the title's are not drawn");
			return;
		}
		RendererShaderD3D11* rectGS = RectGS(m_d, vs, lcr);
		gsStage = rectGS && rectGS->IsCompiled() ? rectGS->GetShader().shader : nullptr;
		if (!gsStage)
			return;
	}
	// points: squares of their size, by the point emulation geometry stage
	// (Direct3D has no point sprites)
	const bool pointSquares = points && !gs;
	if (pointSquares)
	{
		RendererShaderD3D11* pointGS = PointGS(m_d, vs, lcr, std::fabs(m_viewport.Width), std::fabs(m_viewport.Height));
		gsStage = pointGS && pointGS->IsCompiled() ? pointGS->GetShader().shader : nullptr;
		if (!gsStage)
			return;
	}
	// only streamout: nothing rasterized into the targets
	if (m_rasterKill)
		psStage = nullptr;

	m_verticesPerInstance = count;
	d3d_uniform_draw_base(m_drawBase, baseVertex, baseInstance);
	LatteStreamout_PrepareDrawcall(count, instanceCount);

	// indices: converted by the core into the index heap
	Renderer::INDEX_TYPE hostIndexType;
	uint32 hostIndexCount;
	uint32 indexMax = 0;
	Renderer::IndexAllocation indexAllocation;
	LatteIndices_decode(memory_getPointerFromVirtualOffset(indexDataMPTR), indexType, count, mode, indexMax, hostIndexType,
		hostIndexCount, indexAllocation);
	if (hostIndexType != INDEX_TYPE::NONE)
	{
		if (!indexAllocation.rendererInternal)
			return;
		d3d11_bind_index_buffer(&m_binds, m_buffers.index, hostIndexType == INDEX_TYPE::U16 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT,
			(UINT)((uintptr_t)indexAllocation.rendererInternal - 1));
	}

	// vertex and uniform buffers into the cache (bufferCache_upload,
	// buffer_bindVertexBuffers, buffer_bindUniformBuffer), then the stages'
	// uniform vars, which hold the uniform buffers' bases
	uint8 stageUniformModifiedMask = 0;
	LatteBufferCache_Sync(indexMax + baseVertex, baseInstance, instanceCount, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,
		stageUniformModifiedMask);
	d3d11_bind_storage(&m_binds, 0, nullptr);
	draw_fillUniformVars(vs, 0);
	draw_bindResources(vs);
	if (gs)
	{
		draw_fillUniformVars(gs, 2);
		draw_bindResources(gs);
	}
	if (ps)
	{
		draw_fillUniformVars(ps, 1);
		draw_bindResources(ps);
	}
	d3d11_bind_shader(&m_binds, D3D11_STAGE_VERTEX, vsStage);
	d3d11_bind_shader(&m_binds, D3D11_STAGE_GEOMETRY, gsStage);
	d3d11_bind_shader(&m_binds, D3D11_STAGE_PIXEL, psStage);

	// the input layout of the fetch shader at the vertex shader's locations
	{
		VulkanVertexInput vi;
		VulkanPipelineKey_VertexInput(*fetchShader, vs->resourceMapping.attributeMapping, lcr, vi);
		VkVertexInputBindingDescription bindings[Latte::GPU_LIMITS::NUM_VERTEX_BUFFERS];
		VkVertexInputAttributeDescription attributes[LATTE_NUM_MAX_ATTRIBUTE_LOCATIONS];
		for (uint32 i = 0; i < vi.bindingCount; i++)
		{
			bindings[i].binding = vi.bindings[i].binding;
			bindings[i].stride = vi.bindings[i].stride;
			bindings[i].inputRate = vi.bindings[i].inputRate;
		}
		for (uint32 i = 0; i < vi.attributeCount; i++)
		{
			attributes[i].location = vi.attributes[i].location;
			attributes[i].binding = vi.attributes[i].binding;
			attributes[i].format = vi.attributes[i].format;
			attributes[i].offset = vi.attributes[i].offset;
		}
		D3D11_INPUT_ELEMENT_DESC elements[32];
		const uint32_t n = d3d11_input_elements(elements, bindings, vi.bindingCount, attributes, vi.attributeCount);
		ID3D11InputLayout* layout = n ? d3d11_input_layout(m_d, &((RendererShaderD3D11*)vs->shader)->GetShader(), elements, n) : nullptr;
		d3d11_bind_input(&m_binds, layout, d3d11_topology(ia.topology));
	}

	// targets
	if (!m_fbo)
		return;
	for (unsigned i = 0; i < 8; i++)
		d3d11_bind_target(&m_binds, i, m_rasterKill ? nullptr : m_fbo->rtv[i], m_fbo->rtResource[i]);
	d3d11_bind_depth_target(&m_binds, m_rasterKill ? nullptr : m_fbo->dsv, m_fbo->dsResource);
	d3d11_bind_viewport(&m_binds, &m_viewport, &m_scissor);

	// states
	{
		VkPipelineColorBlendAttachmentState att[8];
		VulkanPipelineKey_Blend(lcr, m_fbo->vkFormat, att);
		D3D11_BLEND_DESC blend;
		d3d11_blend_desc(&blend, att, false);

		const VulkanDepthStencilCull dsc = VulkanPipelineKey_DepthStencilCull(lcr);
		d3d11_vk_depth ds;
		ds.cull = dsc.cullMode;
		ds.front = dsc.frontFace;
		// a point's square never culled, its every pixel facing front, as a
		// point's (the stage's squares wind clockwise as Vulkan's viewport has it)
		if (pointSquares)
		{
			ds.cull = VK_CULL_MODE_NONE;
			ds.front = VK_FRONT_FACE_CLOCKWISE;
		}
		ds.depth_test = m_rasterKill ? VK_FALSE : dsc.depthTestEnable;
		// no depth target: nothing written to one
		ds.depth_write = m_fbo->dsv && !m_rasterKill ? dsc.depthWriteEnable : VK_FALSE;
		ds.depth_op = dsc.depthCompareOp;
		ds.stencil_test = m_rasterKill ? VK_FALSE : dsc.stencilTestEnable;
		ds.front_fail = dsc.frontFailOp;
		ds.front_pass = dsc.frontPassOp;
		ds.front_depth_fail = dsc.frontDepthFailOp;
		ds.front_op = dsc.frontCompareOp;
		ds.back_fail = dsc.backFailOp;
		ds.back_pass = dsc.backPassOp;
		ds.back_depth_fail = dsc.backDepthFailOp;
		ds.back_op = dsc.backCompareOp;
		const auto& refMask = lcr.DB_STENCILREFMASK;
		D3D11_DEPTH_STENCIL_DESC depth;
		d3d11_depth_desc(&depth, &ds, (uint8_t)refMask.get_STENCILMASK_F(), (uint8_t)refMask.get_STENCILWRITEMASK_F());

		const VulkanRasterizerEnables re = VulkanPipelineKey_Rasterizer(lcr);
		const bool zClip = !lcr.PA_CL_CLIP_CNTL.get_ZCLIP_FAR_DISABLE();
		D3D11_RASTERIZER_DESC raster;
		d3d11_raster_desc(&raster, &ds, false, re.depthBiasEnable != VK_FALSE, lcr.PA_SU_POLY_OFFSET_FRONT_OFFSET.get_OFFSET(),
			lcr.PA_SU_POLY_OFFSET_FRONT_SCALE.get_SCALE() / 16.0f, lcr.PA_SU_POLY_OFFSET_CLAMP.get_CLAMP(), zClip, false);

		const float* blendColor = (const float*)(LatteGPUState.contextRegister + Latte::REGADDR::CB_BLEND_RED);
		d3d11_bind_states(&m_binds, d3d11_blend(m_d, &blend), blendColor, d3d11_depth(m_d, &depth),
			refMask.get_STENCILREF_F(), d3d11_raster(m_d, &raster));
	}

	d3d11_bind_flush(&m_binds);
	ID3D11DeviceContext1* ctx = d3d11_device_context(m_d);
	if (hostIndexType != INDEX_TYPE::NONE)
		ctx->DrawIndexedInstanced(hostIndexCount, instanceCount, 0, (INT)baseVertex, baseInstance);
	else
		ctx->DrawInstanced(count, instanceCount, baseVertex, baseInstance);
	LatteStreamout_FinishDrawcall(false);
}

void RendererD3D11::streamout_rendererFinishDrawcall()
{
	m_soMask = 0;
}
