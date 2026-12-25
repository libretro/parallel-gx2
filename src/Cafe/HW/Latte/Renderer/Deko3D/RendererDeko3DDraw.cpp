#include "Cafe/HW/Latte/Renderer/Deko3D/RendererDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/LatteTextureDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/RendererShaderDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_state.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_format.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_glsl.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/VulkanPipelineKey.h"
#include "Cafe/HW/Latte/Renderer/RendererCore.h"
#include "Cafe/HW/Latte/Renderer/d3d_uniforms.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteShader.h"
#include "Cafe/HW/Latte/Core/LatteIndices.h"
#include "Cafe/HW/Latte/Core/LatteCachedFBO.h"
#include "Cafe/HW/Latte/Core/FetchShader.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "util/helpers/SharedByKey.h"
#include "util/helpers/ThreadOwned.h"

// A draw, from the registers and what the core set (textures, buffers,
// framebuffer, viewport): Vulkan's reading of the registers
// (VulkanPipelineKey_*) translated by dk_state into deko3d's state structs,
// all of it set on the command buffer through dk_bind, which records only
// what differs. Nothing is compiled or made for a new state: deko3d has no
// pipelines. A draw whose shaders the compile thread has not finished is
// skipped, as the Direct3D renderers do, rather than waited on.

extern bool hasValidFramebufferAttached;

// a stage's uniform var block, the GPU thread's
static float s_uniformData[3][512 * 4];

// The rect emulation geometry stages (rectsEmulationGS_writeSource), one
// for each source, made on the compile thread: the GPU thread writes a
// draw's source into a recycled string and finds its stage by it
static SharedByKey<RendererShaderDeko3D, 256> s_rectGS;

static uint64 RectGSHash(std::string_view src, uint64 h, uint64 mul)
{
	for (unsigned char c : src)
		h = (h ^ c) * mul;
	return h ^ (h >> 31);
}

static RendererShaderDeko3D* RectGS(dk_device* d, LatteDecompilerShader* vs, const LatteContextRegister& lcr)
{
	thread_local std::string* t_src;
	std::string& src = ThreadOwned(t_src);
	LatteDecompiler_SourceBuffers().Take(src);
	rectsEmulationGS_writeSource(src, vs, lcr);
	const uint64 key = RectGSHash(src, 0xcbf29ce484222325ull, 0x100000001b3ull) | 1;
	const uint64 check = RectGSHash(src, 0x9E3779B97F4A7C15ull, 0xff51afd7ed558ccdull);
	bool made = false;
	RendererShaderDeko3D* shader = s_rectGS.Get(key, check, [&] {
		made = true;
		return new RendererShaderDeko3D(d, RendererShader::ShaderType::kGeometry, 0, 0, false, false, std::move(src));
	});
	if (!made)
		LatteDecompiler_SourceBuffers().Give(src);
	return shader;
}

void RendererDeko3D_DeleteRectShaders()
{
	s_rectGS.Clear([](RendererShaderDeko3D* shader) { delete shader; });
}

static enum dk_bind_stage StageOf(LatteConst::ShaderType t)
{
	return t == LatteConst::ShaderType::Pixel ? DK_BIND_PIXEL :
		t == LatteConst::ShaderType::Geometry ? DK_BIND_GEOMETRY : DK_BIND_VERTEX;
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

// the shader's stage once compiled, nullptr while it is not (or where uam
// refused it)
static const DkShader* CompiledStage(LatteDecompilerShader* shader)
{
	if (!shader || shader->hasError || !shader->shader)
		return nullptr;
	auto* s = (RendererShaderDeko3D*)shader->shader;
	if (!s->IsCompiled())
		return nullptr;
	return s->GetShader();
}

// the targets the sequence drew into marked written, as the other
// renderers mark them: the texture cache then copies them into what
// overlaps them (a target the scissor made shorter into the whole surface)
// and reads them back where the title reads them
void RendererDeko3D::draw_endSequence()
{
	if (LatteSHRC_GetActivePixelShader())
		LatteRenderTarget_trackUpdates();
}

void RendererDeko3D::draw_beginSequence()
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

// the room was made for it before the draw's first (dk_device_reserve in
// draw_execute): never submits, so nothing the draw wrote before is let go
bool RendererDeko3D::AllocData(uint32 size, dk_alloc& out)
{
	return dk_data_alloc(m_d, size, DK_UNIFORM_BUF_ALIGNMENT, &out);
}

void RendererDeko3D::draw_fillUniformVars(LatteDecompilerShader* shader, uint32 stage)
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
	// Direct3D's dialect: each sampled unit's swizzle (its view has none in
	// the shader's eyes), each uniform buffer's base in the cache in vec4s
	const uint32 unitBase = TexUnitBase(shader->shaderType), resBase = TexResourceBase(shader->shaderType);
	for (sint32 u = 0; u < LATTE_NUM_MAX_TEX_UNITS; u++)
	{
		if (shader->uniform.loc_texSwizzle[u] < 0)
			continue;
		LatteTextureViewDeko3D* view = m_texUnit[unitBase + u];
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
	// the draw's base vertex and instance, folded into the vertex buffers'
	// addresses (the draw itself starts at zero), which the ids add
	if (shader->uniform.loc_drawBase >= 0)
		memcpy(at(shader->uniform.loc_drawBase), m_drawBase, sizeof(m_drawBase));
	// into the data ring, bound at the block's binding (0, uniformVarsFirst)
	const uint32 size = std::min<uint32>(shader->uniform.uniformRangeSize, sizeof(s_uniformData[0]));
	const sint32 slot = shader->resourceMapping.uniformVarsBufferBindingPoint;
	dk_alloc a;
	if (size && slot >= 0 && slot < DK_BIND_UNIFORMS && AllocData((size + 255) & ~255u, a))
	{
		memcpy(a.cpu, buf, size);
		dk_bind_uniform(&m_binds, StageOf(shader->shaderType), (unsigned)slot, a.gpu, (size + 255) & ~255u);
	}
}

void RendererDeko3D::draw_bindResources(LatteDecompilerShader* shader, uint32 stage)
{
	const auto& lcr = LatteGPUState.contextNew;
	const enum dk_bind_stage bstage = StageOf(shader->shaderType);
	const uint32 unitBase = TexUnitBase(shader->shaderType);
	const sint32 count = shader->resourceMapping.getTextureCount();
	const sint32 first = shader->resourceMapping.getTextureBaseBindingPoint();
	for (sint32 i = 0; i < count; i++)
	{
		const sint32 slot = first + i;
		const sint32 unit = shader->resourceMapping.getRelativeTextureUnitFromRelativeBindingPoint(i);
		if (slot < 0 || slot >= DK_BIND_TEXTURES || unit < 0)
		{
			cemuLog_logOnce(LogType::Force, "deko3d: a texture past binding 31 is not bound");
			continue;
		}
		LatteTextureViewDeko3D* view = m_texUnit[unitBase + unit];
		const Latte::E_DIM dim = shader->textureUnitDim[unit];
		// a view of another dimension than the shader's reads as none, as Vulkan
		if (view && ((dim == Latte::E_DIM::DIM_1D && view->dim != Latte::E_DIM::DIM_1D) ||
			(dim == Latte::E_DIM::DIM_2D && view->dim != Latte::E_DIM::DIM_2D && view->dim != Latte::E_DIM::DIM_2D_MSAA)))
			view = nullptr;
		uint32 image = view ? view->GetDescriptor() : ~0u;
		if (image == ~0u)
			image = m_nullDescriptor;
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
		DkSampler sampler;
		dk_state_sampler(&sampler, &info, border);
		const uint32 samplerSlot = dk_sampler_descriptor(m_d, &sampler);
		if (image != ~0u)
			dk_bind_texture(&m_binds, bstage, (unsigned)slot, dkMakeTextureHandle(image, samplerSlot));
	}
	// the storage buffers, numbered as dk_glsl_rewrite numbers them: the
	// uniform buffers read whole from the cache (uniformBuffersFromCache),
	// then streamout's, by their Vulkan bindings
	int32_t storage[LATTE_NUM_MAX_UNIFORM_BUFFERS + 1];
	unsigned n = 0;
	for (sint32 b = 0; b < LATTE_NUM_MAX_UNIFORM_BUFFERS; b++)
		if (shader->resourceMapping.uniformBuffersBindingPoint[b] >= 0)
			storage[n++] = shader->resourceMapping.uniformBuffersBindingPoint[b];
	const sint32 tf = shader->resourceMapping.tfStorageBindingPoint;
	if (tf >= 0)
		storage[n++] = tf;
	for (sint32 b = 0; b < LATTE_NUM_MAX_UNIFORM_BUFFERS; b++)
	{
		const sint32 binding = shader->resourceMapping.uniformBuffersBindingPoint[b];
		if (binding < 0)
			continue;
		const unsigned slot = dk_glsl_storage_slot(storage, n, binding);
		dk_bind_storage(&m_binds, bstage, slot, m_buffers.cache_gpu, m_buffers.cache_size);
	}
	if (tf >= 0 && m_soMask)
		dk_bind_storage(&m_binds, bstage, dk_glsl_storage_slot(storage, n, tf), m_buffers.streamout_gpu, m_buffers.streamout_size);
}

void RendererDeko3D::draw_execute(uint32 baseVertex, uint32 baseInstance, uint32 instanceCount, uint32 count, MPTR indexDataMPTR,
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
	const VulkanInputAssembly ia = VulkanPipelineKey_InputAssembly(mode);
	if (!ia.supported)
		return;

	LatteDecompilerShader* vs = LatteSHRC_GetActiveVertexShader();
	LatteDecompilerShader* gs = LatteSHRC_GetActiveGeometryShader();
	LatteDecompilerShader* ps = LatteSHRC_GetActivePixelShader();
	const LatteFetchShader* fetchShader = LatteSHRC_GetActiveFetchShader();
	// not compiled yet: the draw is skipped rather than waited for
	const DkShader* vsStage = CompiledStage(vs);
	const DkShader* gsStage = gs ? CompiledStage(gs) : nullptr;
	const DkShader* psStage = ps ? CompiledStage(ps) : nullptr;
	if (!vsStage || !fetchShader || (gs && !gsStage) || (ps && !psStage))
		return;
	// rects: two triangles of three corners, by the emulation geometry shader
	if (rects)
	{
		if (gs)
		{
			cemuLog_logOnce(LogType::Force, "deko3d: rectangles with a geometry shader of the title's are not drawn");
			return;
		}
		RendererShaderDeko3D* rectGS = RectGS(m_d, vs, lcr);
		gsStage = rectGS && rectGS->IsCompiled() ? rectGS->GetShader() : nullptr;
		if (!gsStage)
			return;
	}
	// only streamout: nothing rasterized into the targets
	if (m_rasterKill)
		psStage = nullptr;
	if (!m_fbo)
		return;
	// a list grown large goes to the GPU before this draw records anything
	if (dk_device_should_submit(m_d))
		dk_device_submit(m_d);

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
		dk_bind_index_buffer(&m_binds, hostIndexType == INDEX_TYPE::U16 ? DkIdxFormat_Uint16 : DkIdxFormat_Uint32,
			dk_index_address(&m_buffers, (uint32)((uintptr_t)indexAllocation.rendererInternal - 1)));
	}
	dk_bind_restart(&m_binds, ia.primitiveRestartEnable != VK_FALSE, hostIndexType == INDEX_TYPE::U16 ? 0xFFFFu : 0xFFFFFFFFu);

	// vertex and uniform buffers into the cache (bufferCache_upload,
	// buffer_bindVertexBuffers, buffer_bindUniformBuffer), then the stages'
	// uniform vars, which hold the uniform buffers' bases
	uint8 stageUniformModifiedMask = 0;
	LatteBufferCache_Sync(indexMax + baseVertex, baseInstance, instanceCount, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,
		stageUniformModifiedMask);
	// room for the stages' uniform vars made now, submitting first where
	// the ring needs it, so that no allocation of the draw's has to: a
	// submit between them would let the ring hand out again what the draw
	// had written before it
	{
		uint32 need = 0;
		for (LatteDecompilerShader* shader : { vs, gs, ps })
			if (shader)
				need += ((std::min<uint32>(shader->uniform.uniformRangeSize, sizeof(s_uniformData[0])) + 255) & ~255u) * 2 + 256;
		dk_device_reserve(m_d, need);
	}
	dk_bind_clear_resources(&m_binds);
	draw_fillUniformVars(vs, 0);
	draw_bindResources(vs, 0);
	if (gs)
	{
		draw_fillUniformVars(gs, 2);
		draw_bindResources(gs, 2);
	}
	if (ps)
	{
		draw_fillUniformVars(ps, 1);
		draw_bindResources(ps, 1);
	}
	dk_bind_shader(&m_binds, DK_BIND_VERTEX, vsStage);
	dk_bind_shader(&m_binds, DK_BIND_GEOMETRY, gsStage);
	dk_bind_shader(&m_binds, DK_BIND_PIXEL, psStage);

	// the vertex layout of the fetch shader at the vertex shader's
	// locations: each buffer at the draw's first vertex (or instance, for
	// one stepped by instance), the draw counting from zero
	{
		VulkanVertexInput vi;
		VulkanPipelineKey_VertexInput(*fetchShader, vs->resourceMapping.attributeMapping, lcr, vi);
		DkVtxBufferState buffers[DK_BIND_VERTEX_BUFFERS]{};
		DkVtxAttribState attribs[DK_BIND_ATTRIBS]{};
		uint32 bufferCount = 0, attribCount = 0;
		for (uint32 i = 0; i < DK_BIND_VERTEX_BUFFERS; i++)
			dk_bind_vertex_buffer(&m_binds, i, 0, 0);
		for (uint32 i = 0; i < vi.bindingCount; i++)
		{
			const uint32 b = vi.bindings[i].binding;
			if (b >= DK_BIND_VERTEX_BUFFERS)
				continue;
			const bool perInstance = vi.bindings[i].inputRate == VK_VERTEX_INPUT_RATE_INSTANCE;
			buffers[b].stride = vi.bindings[i].stride;
			buffers[b].divisor = perInstance ? std::max<uint32>(1, vi.bindings[i].divisor) : 0;
			bufferCount = std::max(bufferCount, b + 1);
			const VertexBuffer& vb = m_vertexBuffers[b];
			const uint32 skip = std::min<uint32>(vb.size, (perInstance ? baseInstance : baseVertex) * vi.bindings[i].stride);
			dk_bind_vertex_buffer(&m_binds, b, m_buffers.cache_gpu + vb.offset + skip, std::max<uint32>(vb.size - skip, 4));
		}
		for (uint32 i = 0; i < vi.attributeCount; i++)
		{
			const uint32 loc = vi.attributes[i].location;
			DkVtxAttribSize size;
			DkVtxAttribType type;
			if (loc >= DK_BIND_ATTRIBS || !dk_vertex_format(vi.attributes[i].format, &size, &type))
				continue;
			attribs[loc].bufferId = vi.attributes[i].binding;
			attribs[loc].offset = vi.attributes[i].offset;
			attribs[loc].size = size;
			attribs[loc].type = type;
			attribCount = std::max(attribCount, loc + 1);
		}
		// the locations between, read as zeroes
		for (uint32 i = 0; i < attribCount; i++)
			if (attribs[i].type == DkVtxAttribType_None)
			{
				attribs[i].isFixed = 1;
				attribs[i].size = DkVtxAttribSize_1x32;
				attribs[i].type = DkVtxAttribType_Uint;
			}
		dk_bind_vertex_layout(&m_binds, buffers, bufferCount, attribs, attribCount);
	}

	// targets
	{
		DkImageView noTargets[8]{};
		dk_bind_targets(&m_binds, m_rasterKill ? noTargets : m_fbo->targets, m_rasterKill ? 0 : m_fbo->targetMask,
			!m_rasterKill && m_fbo->hasDepth ? &m_fbo->depth : nullptr);
		dk_bind_viewport(&m_binds, &m_viewport, &m_scissor);
	}

	// states
	{
		VkPipelineColorBlendAttachmentState att[8];
		VulkanPipelineKey_Blend(lcr, m_fbo->vkFormat, att);
		DkColorState color;
		DkColorWriteState write;
		DkBlendState blend[8];
		dk_state_blend(att, &color, &write, blend);

		const VulkanDepthStencilCull dsc = VulkanPipelineKey_DepthStencilCull(lcr);
		dk_vk_depth ds;
		ds.cull = dsc.cullMode;
		ds.front = dsc.frontFace;
		ds.depth_test = m_rasterKill ? VK_FALSE : dsc.depthTestEnable;
		// no depth target: nothing written to one
		ds.depth_write = m_fbo->hasDepth && !m_rasterKill ? dsc.depthWriteEnable : VK_FALSE;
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
		DkDepthStencilState depth;
		dk_state_depth(&depth, &ds);

		const VulkanRasterizerEnables re = VulkanPipelineKey_Rasterizer(lcr);
		const bool zClip = !lcr.PA_CL_CLIP_CNTL.get_ZCLIP_FAR_DISABLE();
		DkRasterizerState raster;
		dk_state_raster(&raster, &ds, re.depthBiasEnable != VK_FALSE, zClip);
		if (m_rasterKill)
			raster.rasterizerEnable = 0;
		dk_bind_states(&m_binds, &raster, &color, &write, blend, &depth);
		const auto& refMask = lcr.DB_STENCILREFMASK;
		dk_bind_stencil(&m_binds, (uint8_t)refMask.get_STENCILREF_F(), (uint8_t)refMask.get_STENCILMASK_F(),
			(uint8_t)refMask.get_STENCILWRITEMASK_F());
		dk_bind_depth_bias(&m_binds, lcr.PA_SU_POLY_OFFSET_FRONT_OFFSET.get_OFFSET(), lcr.PA_SU_POLY_OFFSET_FRONT_SCALE.get_SCALE() / 16.0f,
			lcr.PA_SU_POLY_OFFSET_CLAMP.get_CLAMP());
		dk_bind_blend_constant(&m_binds, (const float*)(LatteGPUState.contextRegister + Latte::REGADDR::CB_BLEND_RED));
		const float pointWidth = (float)lcr.PA_SU_POINT_SIZE.get_WIDTH() / 8.0f;
		dk_bind_point_size(&m_binds, pointWidth == 0.0f ? 1.0f / 8.0f : pointWidth);
	}

	// a target of the draw's own, or of the one before, that it samples
	if (LatteGPUState.requiresTextureBarrier)
		dk_device_drawn(m_d);
	dk_bind_flush(&m_binds);
	DkCmdBuf cmd = dk_device_cmd(m_d);
	const DkPrimitive prim = dk_state_primitive(ia.topology);
	if (hostIndexType != INDEX_TYPE::NONE)
		dkCmdBufDrawIndexed(cmd, prim, hostIndexCount, instanceCount, 0, 0, 0);
	else
		dkCmdBufDraw(cmd, prim, count, instanceCount, 0, 0);
	LatteStreamout_FinishDrawcall(false);
}
