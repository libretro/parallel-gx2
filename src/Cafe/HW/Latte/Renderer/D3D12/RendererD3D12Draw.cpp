#include "Cafe/HW/Latte/Renderer/D3D12/RendererD3D12.h"
#include "Cafe/HW/Latte/Renderer/D3D12/LatteTextureD3D12.h"
#include "Cafe/HW/Latte/Renderer/D3D12/RendererShaderD3D12.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/VulkanPipelineKey.h"
#include "Cafe/HW/Latte/Renderer/RendererCore.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"
#include "Cafe/HW/Latte/Renderer/upscaler.h"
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
// (VulkanPipelineKey_*) translated by d3d12_state into a pipeline's state,
// whose pipeline is made on the compile threads the first time it is
// seen; everything bound through d3d12_bind, which records only what
// differs. A draw whose stages or pipeline the compile threads have not
// finished is skipped, as one the GPU thread would otherwise wait on.

extern bool hasValidFramebufferAttached;

// a stage's uniform var block, the GPU thread's
static float s_uniformData[3][512 * 4];

// The pipelines, by their state and stages: made by the compile threads,
// found by the draws
static SharedByKey<PipelineD3D12, 16384> s_pipelines;

// The emulation geometry stages (rectsEmulationGS_writeSource,
// pointsEmulationGS_writeSource), one for each source, made on the compile
// threads: the GPU thread writes a draw's source into a recycled string and
// finds its stage by it
static SharedByKey<RendererShaderD3D12, 256> s_rectGS;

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
static RendererShaderD3D12* EmulationGS(F write)
{
	thread_local std::string* t_src;
	std::string& src = ThreadOwned(t_src);
	LatteDecompiler_SourceBuffers().Take(src);
	write(src);
	const uint64 key = RectGSHash(src, 0xcbf29ce484222325ull, 0x100000001b3ull) | 1;
	const uint64 check = RectGSHash(src, 0x9E3779B97F4A7C15ull, 0xff51afd7ed558ccdull);
	bool made = false;
	RendererShaderD3D12* shader = s_rectGS.Get(key, check, [&] {
		made = true;
		return new RendererShaderD3D12(RendererShader::ShaderType::kGeometry, 0, 0, false, false, std::move(src));
	});
	if (!made)
		LatteDecompiler_SourceBuffers().Give(src);
	return shader;
}

static RendererShaderD3D12* RectGS(LatteDecompilerShader* vs, const LatteContextRegister& lcr)
{
	return EmulationGS([&](std::string& src) { rectsEmulationGS_writeSource(src, vs, lcr); });
}

// a point's square (points_gs.h) in a viewport of @width x @height
static RendererShaderD3D12* PointGS(LatteDecompilerShader* vs, const LatteContextRegister& lcr, float width, float height)
{
	return EmulationGS([&](std::string& src) { pointsEmulationGS_writeSource(src, vs, lcr, width, height); });
}

// the upscaler's motion pipelines (d3d12_motion.h), by their state, vertex
// variant and pixel stage: made by the compile threads too
static SharedByKey<PipelineD3D12, 4096> s_motionPipelines;

void RendererD3D12_DeletePipelines()
{
	s_pipelines.Clear([](PipelineD3D12* p) { delete p; });
	s_motionPipelines.Clear([](PipelineD3D12* p) { delete p; });
	s_rectGS.Clear([](RendererShaderD3D12* shader) { delete shader; });
}

static uint64 HashBytes(const void* p, size_t n, uint64 h, uint64 mul)
{
	const unsigned char* c = (const unsigned char*)p;
	for (size_t i = 0; i < n; i++)
		h = (h ^ c[i]) * mul;
	return h;
}

// The pipeline of @state and the stages, once made: nullptr while the
// compile threads have it, or where Direct3D refused it
static ID3D12PipelineState* PipelineOf(d3d12_device* d, const d3d12_pipeline_state& state, RendererShaderD3D12* vs,
	RendererShaderD3D12* gs, RendererShaderD3D12* ps)
{
	const uint64 ids[3] = { vs->GetId(), gs ? gs->GetId() : 0, ps ? ps->GetId() : 0 };
	uint64 key = HashBytes(&state, sizeof(state), 0xcbf29ce484222325ull, 0x100000001b3ull);
	key = HashBytes(ids, sizeof(ids), key, 0x100000001b3ull);
	uint64 check = HashBytes(&state, sizeof(state), 0x9E3779B97F4A7C15ull, 0xff51afd7ed558ccdull);
	check = HashBytes(ids, sizeof(ids), check, 0xff51afd7ed558ccdull);
	PipelineD3D12* p = s_pipelines.Get(key | 1, check, [&] {
		return new PipelineD3D12(d, state, &vs->GetShader(), gs ? &gs->GetShader() : nullptr, ps ? &ps->GetShader() : nullptr);
	});
	if (!p)
	{
		cemuLog_logOnce(LogType::Force, "Direct3D 12: the pipeline table is full");
		return nullptr;
	}
	return p->IsDone() ? p->Get() : nullptr;
}

static enum d3d12_stage StageOf(LatteConst::ShaderType t)
{
	return t == LatteConst::ShaderType::Pixel ? D3D12_STAGE_PIXEL :
		t == LatteConst::ShaderType::Geometry ? D3D12_STAGE_GEOMETRY : D3D12_STAGE_VERTEX;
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

// the shader's stage once compiled, nullptr while it is not (or where rslc
// refused it)
static RendererShaderD3D12* CompiledStage(LatteDecompilerShader* shader)
{
	if (!shader || shader->hasError || !shader->shader)
		return nullptr;
	auto* s = (RendererShaderD3D12*)shader->shader;
	if (!s->IsCompiled() || !s->GetShader().code)
		return nullptr;
	return s;
}

// the targets the sequence drew into marked written, as the other
// renderers mark them: the texture cache then copies them into what
// overlaps them (a target the scissor made shorter into the whole surface)
// and reads them back where the title reads them
void RendererD3D12::draw_endSequence()
{
	if (LatteSHRC_GetActivePixelShader())
		LatteRenderTarget_trackUpdates();
}

void RendererD3D12::draw_beginSequence()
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

void RendererD3D12::draw_fillUniformVars(LatteDecompilerShader* shader, uint32 stage)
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
		LatteTextureViewD3D12* view = m_texUnit[unitBase + u];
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
	// to the upload ring, a root view at b0 (uniformVarsFirst)
	const uint32 size = std::min<uint32>(shader->uniform.uniformRangeSize, sizeof(s_uniformData[0]));
	d3d12_upload u;
	if (size && shader->resourceMapping.uniformVarsBufferBindingPoint == 0 && d3d12_upload_alloc(m_d, size, 256, &u))
	{
		memcpy(u.cpu, buf, size);
		d3d12_bind_constants(&m_binds, StageOf(shader->shaderType), u.gpu);
	}
}

void RendererD3D12::draw_bindResources(LatteDecompilerShader* shader)
{
	const auto& lcr = LatteGPUState.contextNew;
	const enum d3d12_stage stage = StageOf(shader->shaderType);
	const uint32 unitBase = TexUnitBase(shader->shaderType);
	const sint32 count = shader->resourceMapping.getTextureCount();
	const sint32 first = shader->resourceMapping.getTextureBaseBindingPoint();
	const D3D12_CPU_DESCRIPTOR_HANDLE none{};
	for (sint32 i = 0; i < count; i++)
	{
		const sint32 slot = first + i;
		const sint32 unit = shader->resourceMapping.getRelativeTextureUnitFromRelativeBindingPoint(i);
		if (slot < 0 || slot >= D3D12_BIND_SAMPLERS || unit < 0)
		{
			cemuLog_logOnce(LogType::Force, "Direct3D 12: a texture past sampler slot 15 is not bound");
			continue;
		}
		LatteTextureViewD3D12* view = m_texUnit[unitBase + unit];
		const Latte::E_DIM dim = shader->textureUnitDim[unit];
		// a view of another dimension than the shader's reads as none, as Vulkan
		if (view && ((dim == Latte::E_DIM::DIM_1D && view->dim != Latte::E_DIM::DIM_1D) ||
			(dim == Latte::E_DIM::DIM_2D && view->dim != Latte::E_DIM::DIM_2D && view->dim != Latte::E_DIM::DIM_2D_MSAA)))
			view = nullptr;
		const D3D12_CPU_DESCRIPTOR_HANDLE srv = view ? view->GetSRV() : none;
		if (srv.ptr)
			view->Transition(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		d3d12_bind_texture(&m_binds, stage, (unsigned)slot, srv);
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
		D3D12_SAMPLER_DESC desc;
		d3d12_sampler_desc(&desc, &info, border);
		d3d12_bind_sampler(&m_binds, stage, (unsigned)slot, d3d12_sampler_get(m_samplers.get(), &desc));
	}
	// streamout's storage buffer, where this stage writes it
	const sint32 tf = shader->resourceMapping.tfStorageBindingPoint;
	if (tf >= 0 && tf < D3D12_BIND_UAVS && m_soMask)
		d3d12_bind_storage(&m_binds, (unsigned)tf, d3d12_slot_cpu(m_d, D3D12_HEAP_VIEWS, m_buffers.streamout_uav));
	// uniform buffers read whole from the cache (uniformBuffersFromCache)
	for (sint32 b = 0; b < LATTE_NUM_MAX_UNIFORM_BUFFERS; b++)
	{
		const sint32 slot = shader->resourceMapping.uniformBuffersBindingPoint[b];
		if (slot < 0)
			continue;
		if (slot >= D3D12_BIND_SRVS)
		{
			cemuLog_logOnce(LogType::Force, "Direct3D 12: a uniform buffer past shader view slot 31 is not bound");
			continue;
		}
		d3d12_bind_texture(&m_binds, stage, (unsigned)slot, d3d12_slot_cpu(m_d, D3D12_HEAP_VIEWS, m_buffers.cache_srv));
	}
}

void RendererD3D12::draw_execute(uint32 baseVertex, uint32 baseInstance, uint32 instanceCount, uint32 count, MPTR indexDataMPTR,
	Latte::LATTE_VGT_DMA_INDEX_TYPE::E_INDEX_TYPE indexType, const LatteDrawcallContext& drawcallContext)
{
	if (m_skipSequence || !m_buffersMade)
		return;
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
	if (!m_fbo)
		return;

	LatteDecompilerShader* vs = LatteSHRC_GetActiveVertexShader();
	LatteDecompilerShader* gs = LatteSHRC_GetActiveGeometryShader();
	LatteDecompilerShader* ps = LatteSHRC_GetActivePixelShader();
	const LatteFetchShader* fetchShader = LatteSHRC_GetActiveFetchShader();
	// not compiled yet: the draw is skipped rather than waited for
	RendererShaderD3D12* vsStage = CompiledStage(vs);
	RendererShaderD3D12* gsStage = gs ? CompiledStage(gs) : nullptr;
	RendererShaderD3D12* psStage = ps ? CompiledStage(ps) : nullptr;
	if (!vsStage || !fetchShader || (gs && !gsStage) || (ps && !psStage))
		return;
	// rects: two triangles of three corners, by the emulation geometry stage
	if (rects)
	{
		if (gs)
		{
			cemuLog_logOnce(LogType::Force, "Direct3D 12: rectangles with a geometry shader of the title's are not drawn");
			return;
		}
		RendererShaderD3D12* rectGS = RectGS(vs, lcr);
		gsStage = rectGS && rectGS->IsCompiled() && rectGS->GetShader().code ? rectGS : nullptr;
		if (!gsStage)
			return;
	}
	// points: squares of their size, by the point emulation geometry stage
	// (Direct3D has no point sprites)
	const bool pointSquares = points && !gs;
	if (pointSquares)
	{
		RendererShaderD3D12* pointGS = PointGS(vs, lcr, std::fabs(m_viewport.Width), std::fabs(m_viewport.Height));
		gsStage = pointGS && pointGS->IsCompiled() && pointGS->GetShader().code ? pointGS : nullptr;
		if (!gsStage)
			return;
	}
	// only streamout: nothing rasterized into the targets
	if (m_rasterKill)
		psStage = nullptr;

	// the pipeline's state, as Vulkan reads the registers
	d3d12_pipeline_state state;
	d3d12_pipeline_state_init(&state);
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
		state.element_count = d3d12_input_elements(state.elements, bindings, vi.bindingCount, attributes, vi.attributeCount);
	}
	state.topology = d3d12_topology_type(ia.topology);
	{
		VkPipelineColorBlendAttachmentState att[8];
		VulkanPipelineKey_Blend(lcr, m_fbo->vkFormat, att);
		d3d12_blend_desc(&state.blend, att, false);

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
		ds.depth_write = m_fbo->dsv.ptr && !m_rasterKill ? dsc.depthWriteEnable : VK_FALSE;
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
		d3d12_depth_desc(&state.depth, &ds, (uint8_t)refMask.get_STENCILMASK_F(), (uint8_t)refMask.get_STENCILWRITEMASK_F());

		const VulkanRasterizerEnables re = VulkanPipelineKey_Rasterizer(lcr);
		const bool zClip = !lcr.PA_CL_CLIP_CNTL.get_ZCLIP_FAR_DISABLE();
		d3d12_raster_desc(&state.raster, &ds, false, re.depthBiasEnable != VK_FALSE, lcr.PA_SU_POLY_OFFSET_FRONT_OFFSET.get_OFFSET(),
			lcr.PA_SU_POLY_OFFSET_FRONT_SCALE.get_SCALE() / 16.0f, lcr.PA_SU_POLY_OFFSET_CLAMP.get_CLAMP(), zClip, false);
	}
	for (unsigned i = 0; i < 8; i++)
		state.targets[i] = m_rasterKill || !m_fbo->rtv[i].ptr ? DXGI_FORMAT_UNKNOWN : m_fbo->rtFormat[i];
	state.depth_format = m_rasterKill || !m_fbo->dsv.ptr ? DXGI_FORMAT_UNKNOWN : m_fbo->dsFormat;

	m_verticesPerInstance = count;
	d3d_uniform_draw_base(m_drawBase, baseVertex, baseInstance);
	LatteStreamout_PrepareDrawcall(count, instanceCount);

	// indices: converted by the core into the index heap, where the GPU
	// reads them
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
		const uint32 offset = (uint32)((uintptr_t)indexAllocation.rendererInternal - 1);
		const bool u16 = hostIndexType == INDEX_TYPE::U16;
		d3d12_bind_index_buffer(&m_binds, m_buffers.index_gpu + offset, m_buffers.index_heap.granules * D3D12_INDEX_GRANULE - offset,
			u16 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT);
		// strips cut at the index of all ones, as Direct3D 11 and Vulkan
		state.strip_cut = u16 ? D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFF : D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFFFFFF;
	}

	// the pipeline: made by the compile threads, the draw skipped until then
	ID3D12PipelineState* pso = PipelineOf(m_d, state, vsStage, gsStage, psStage);
	if (!pso)
	{
		LatteStreamout_FinishDrawcall(false);
		return;
	}

	// vertex and uniform buffers into the cache (bufferCache_upload,
	// buffer_bindVertexBuffers, buffer_bindUniformBuffer), then the stages'
	// uniform vars, which hold the uniform buffers' bases
	uint8 stageUniformModifiedMask = 0;
	LatteBufferCache_Sync(indexMax + baseVertex, baseInstance, instanceCount, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,
		stageUniformModifiedMask);
	const D3D12_CPU_DESCRIPTOR_HANDLE none{};
	for (unsigned i = 0; i < D3D12_BIND_UAVS; i++)
		d3d12_bind_storage(&m_binds, i, none);
	draw_fillUniformVars(vs, 0);
	draw_bindResources(vs);
	if (gs)
	{
		draw_fillUniformVars(gs, 2);
		draw_bindResources(gs);
	}
	else
		for (unsigned i = 0; i < D3D12_BIND_SRVS; i++)
			d3d12_bind_texture(&m_binds, D3D12_STAGE_GEOMETRY, i, none);
	if (ps)
	{
		draw_fillUniformVars(ps, 1);
		draw_bindResources(ps);
	}
	d3d12_bind_pipeline(&m_binds, pso, (D3D_PRIMITIVE_TOPOLOGY)d3d11_topology(ia.topology));

	// targets, moved to where a draw writes them after the textures read
	for (unsigned i = 0; i < 8; i++)
	{
		const bool on = !m_rasterKill && m_fbo->rtv[i].ptr;
		if (on)
			m_fbo->rtView[i]->Transition(D3D12_RESOURCE_STATE_RENDER_TARGET);
		d3d12_bind_target(&m_binds, i, on ? m_fbo->rtv[i] : none);
	}
	const bool depthOn = !m_rasterKill && m_fbo->dsv.ptr;
	if (depthOn)
		m_fbo->dsView->Transition(D3D12_RESOURCE_STATE_DEPTH_WRITE);
	d3d12_bind_depth_target(&m_binds, depthOn ? m_fbo->dsv : none);
	// into the upscaler's scene: jittered (upscaler.h)
	const bool scene = m_motion && depthOn && draw_upscalerScene();
	D3D12_VIEWPORT viewport = m_viewport;
	if (scene)
	{
		float jx, jy;
		upscaler_jitter(&jx, &jy);
		viewport.TopLeftX += jx;
		viewport.TopLeftY += jy;
	}
	d3d12_bind_viewport(&m_binds, &viewport, &m_scissor);
	const float* blendColor = (const float*)(LatteGPUState.contextRegister + Latte::REGADDR::CB_BLEND_RED);
	d3d12_bind_states(&m_binds, blendColor, lcr.DB_STENCILREFMASK.get_STENCILREF_F());
	d3d12_buffers_for_draw(&m_buffers);

	if (!d3d12_bind_flush(&m_binds))
	{
		cemuLog_logOnce(LogType::Force, "Direct3D 12: a draw's tables did not fit the shader-visible rings");
		LatteStreamout_FinishDrawcall(false);
		return;
	}
	ID3D12GraphicsCommandList* l = d3d12_device_list(m_d);
	if (hostIndexType != INDEX_TYPE::NONE)
		l->DrawIndexedInstanced(hostIndexCount, instanceCount, 0, (INT)baseVertex, baseInstance);
	else
		l->DrawInstanced(count, instanceCount, baseVertex, baseInstance);
	// the scene's draws again in the motion pass, with what they had bound
	if (scene && !gsStage && !vs->hasStreamoutBufferWrite && !m_soMask)
		draw_upscalerRecord(vs, vsStage, state, baseVertex, baseInstance, instanceCount, count, indexDataMPTR,
			hostIndexType != INDEX_TYPE::NONE, hostIndexCount, indexMax);
	LatteStreamout_FinishDrawcall(false);
}

// --- the frontend's temporal upscaler (upscaler.h, d3d12_motion.h) -----------

// Whether the draw about to be made goes into the scene: counted towards
// the next frame's choice of it
bool RendererD3D12::draw_upscalerScene()
{
	LatteTextureViewD3D12* depthView = m_fbo->dsView;
	if (!upscaler_active() || !depthView)
		return false;
	sint32 w, h;
	depthView->baseTexture->GetEffectiveSize(w, h, depthView->firstMip);
	if (!upscaler_scene_draw((uint64)(uintptr_t)depthView->baseTexture, (unsigned)w, (unsigned)h))
		return false;
	m_motionSceneView = depthView;
	return true;
}

// A scene draw, drawn: recorded with its vertex stage's motion variant, once
// the compile threads have made its motion pipeline (it stands still till
// then)
void RendererD3D12::draw_upscalerRecord(LatteDecompilerShader* vs, RendererShaderD3D12* vsStage, const d3d12_pipeline_state& state,
	uint32 baseVertex, uint32 baseInstance, uint32 instanceCount, uint32 count, MPTR indexDataMPTR, bool indexed,
	uint32 hostIndexCount, uint32 indexMax)
{
	const d3d12_shader& variant = vsStage->GetMotion();
	const d3d12_shader* pixel = d3d12_motion_pixel(m_motion, vsStage->GetMotionLocation());
	if (!variant.code || !pixel)
		return;
	const uint32 perInstance = indexed ? indexMax + 1 : count;
	// the draw's signature: its shader, buffers and counts
	uint64 sig = vs->baseHash * 0x9E3779B97F4A7C15ull ^ vs->auxHash;
	sig = (sig ^ indexDataMPTR) * 0x100000001B3ull;
	sig = (sig ^ ((uint64)count << 32 | instanceCount)) * 0x100000001B3ull;
	for (uint32 i = 0; i < D3D12_BIND_VBS; i++)
		sig = (sig ^ m_binds.want.vb[i].BufferLocation) * 0x100000001B3ull;
	uint32 first;
	sint32 prev;
	if (!upscaler_draw(sig, perInstance * instanceCount, &first, &prev))
		return;
	d3d12_pipeline_state ms;
	d3d12_motion_pipeline_state(&ms, &state);
	const uint64 ids[2] = { vsStage->GetId(), vsStage->GetMotionLocation() };
	uint64 key = HashBytes(&ms, sizeof(ms), 0xcbf29ce484222325ull, 0x100000001b3ull);
	key = HashBytes(ids, sizeof(ids), key, 0x100000001b3ull);
	uint64 check = HashBytes(&ms, sizeof(ms), 0x9E3779B97F4A7C15ull, 0xff51afd7ed558ccdull);
	check = HashBytes(ids, sizeof(ids), check, 0xff51afd7ed558ccdull);
	PipelineD3D12* p = s_motionPipelines.Get(key | 1, check, [&] { return new PipelineD3D12(m_d, ms, &variant, nullptr, pixel); });
	if (!p || !p->IsDone() || !p->Get())
		return;
	glsl_motion_push push;
	d3d12_motion_push(&push, first, prev, perInstance, baseVertex, baseInstance);
	d3d12_motion_record(m_motion, &m_binds, p->Get(), indexed ? hostIndexCount : count, instanceCount, baseVertex, baseInstance, &push);
}

void RendererD3D12::Upscaler_BeginFrame()
{
	upscaler_begin_frame();
	d3d12_motion_begin_frame(m_motion);
	m_motionSubmitted = false;
	m_motionSceneView = nullptr;
}

void RendererD3D12::Upscaler_Present(LatteTextureD3D12* picture, bool tvAlone)
{
	if (!upscaler_active() || m_motionSubmitted)
		return;
	sint32 w, h;
	picture->GetEffectiveSize(w, h, 0);
	upscaler_scanned_out((unsigned)w, (unsigned)h);
	// the scene's depth, the picture's size: the frame goes to the upscaler
	// with its vectors; any other picture (both screens, a scene of another
	// size, none yet) goes as it is
	// (the view this frame's scene draws used: drawn into, so alive)
	LatteTextureViewD3D12* view = m_motionSceneView;
	if (!tvAlone || !view || view->firstMip != 0 || view->firstSlice != 0)
		return;
	sint32 dw, dh;
	view->baseTexture->GetEffectiveSize(dw, dh, 0);
	if (dw != w || dh != h)
		return;
	struct retro_hw_upscaler_image vectors, depth;
	if (!d3d12_motion_run(m_motion, &view->GetBase()->GetTexture(), view->GetDSV(), (uint32)w, (uint32)h,
			m_motionFrame++ % D3D12_MOTION_SLOTS, &vectors, &depth))
		return;
	upscaler_submit(&vectors, &depth, 0);
	m_motionSubmitted = true;
}

void RendererD3D12::streamout_rendererFinishDrawcall()
{
	m_soMask = 0;
}
