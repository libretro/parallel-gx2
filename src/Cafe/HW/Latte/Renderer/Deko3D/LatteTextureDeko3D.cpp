#include "Cafe/HW/Latte/Renderer/Deko3D/LatteTextureDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/RendererDeko3D.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_format.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"

static enum dk_dim DimOf(Latte::E_DIM dim)
{
	switch (dim)
	{
	case Latte::E_DIM::DIM_1D:
		return DK_DIM_1D;
	case Latte::E_DIM::DIM_2D_ARRAY:
		return DK_DIM_2D_ARRAY;
	case Latte::E_DIM::DIM_3D:
		return DK_DIM_3D;
	case Latte::E_DIM::DIM_CUBEMAP:
		return DK_DIM_CUBE_ARRAY;
	default:
		// 2D, and 2D MSAA as the other renderers hold it: one sample
		return DK_DIM_2D;
	}
}

LatteTextureDeko3D::LatteTextureDeko3D(RendererDeko3D* r, Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress,
	Latte::E_GX2SURFFMT format, uint32 width, uint32 height, uint32 depth, uint32 pitch, uint32 mipLevels, uint32 swizzle,
	Latte::E_HWTILEMODE tileMode, bool isDepth)
	: LatteTexture(dim, physAddress, physMipAddress, format, width, height, depth, pitch, mipLevels, swizzle, tileMode, isDepth), m_r(r)
{
	sint32 w = width, h = height, d = depth;
	if (overwriteInfo.hasResolutionOverwrite)
	{
		w = overwriteInfo.width;
		h = overwriteInfo.height;
		d = overwriteInfo.depth;
	}
	w = std::max(1, w);
	h = dim == Latte::E_DIM::DIM_1D ? 1 : std::max(1, h);
	d = std::max(1, d);
	const DkImageFormat f = r->GetHostFormat(format, isDepth, &m_isAlternateFormat);
	if (f == DkImageFormat_None ||
		!dk_texture_make(r->GetDevice(), &m_texture, DimOf(dim), f, (uint32_t)w, (uint32_t)h, (uint32_t)d,
			(uint32_t)std::max<sint32>(1, mipLevels)))
		cemuLog_log(LogType::Force, "deko3d: texture {}x{}x{} of format {:04x} not made", w, h, d, (uint32)format);
}

LatteTextureDeko3D::~LatteTextureDeko3D()
{
	// views the core still holds go with the texture first (~LatteTexture),
	// their descriptors with them, before its memory goes here
	dk_texture_free(m_r->GetDevice(), &m_texture);
}

LatteTextureView* LatteTextureDeko3D::CreateView(Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount,
	sint32 firstSlice, sint32 sliceCount)
{
	cemu_assert_debug(mipCount > 0 && sliceCount > 0);
	return new LatteTextureViewDeko3D(m_r, this, dim, format, firstMip, mipCount, firstSlice, sliceCount);
}

LatteTextureViewDeko3D::LatteTextureViewDeko3D(RendererDeko3D* r, LatteTextureDeko3D* texture, Latte::E_DIM dim,
	Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount, sint32 firstSlice, sint32 sliceCount)
	: LatteTextureView(texture, firstMip, mipCount, firstSlice, sliceCount, dim, format), m_r(r), m_viewFormat(DkImageFormat_None)
{
	// a view in another format of the texture's texel size is made in it
	// (deko3d views any format of a size); one of another size reads the
	// texture's own
	if (format != texture->format && !texture->overwriteInfo.hasFormatOverwrite)
	{
		const DkImageFormat f = r->GetHostFormat(format, texture->isDepth);
		const DkImageFormat own = texture->GetTexture().format;
		if (f != DkImageFormat_None && f != own && !dk_format_is_depth(f) && !dk_format_is_depth(own)
			&& dk_format_block_bytes(f) == dk_format_block_bytes(own) && dk_format_block_side(f) == dk_format_block_side(own))
			m_viewFormat = f;
	}
}

LatteTextureViewDeko3D::~LatteTextureViewDeko3D()
{
	if (m_descriptor != ~0u)
		dk_image_descriptor_release(m_r->GetDevice(), m_descriptor);
}

uint32 LatteTextureViewDeko3D::GetDescriptor()
{
	if (m_descriptor == ~0u)
	{
		dk_texture& t = GetBase()->GetTexture();
		if (!t.made)
			return ~0u;
		DkImageView view;
		enum dk_dim d = DimOf(dim);
		// a 3D texture's all its slices; an array's or a cube map's layers
		dk_texture_view(&t, &view, d, m_viewFormat, (uint32)firstMip, (uint32)numMip, (uint32)firstSlice, (uint32)numSlice, false);
		m_descriptor = dk_image_descriptor(m_r->GetDevice(), &view);
	}
	return m_descriptor;
}

bool LatteTextureViewDeko3D::GetTargetView(DkImageView& out)
{
	dk_texture& t = GetBase()->GetTexture();
	if (!t.made || !t.render_target)
		return false;
	const enum dk_dim d = t.dim == DK_DIM_3D ? DK_DIM_3D : numSlice > 1 || t.dim != DK_DIM_2D ? DK_DIM_2D_ARRAY : DK_DIM_2D;
	dk_texture_view(&t, &out, d, m_viewFormat, (uint32)firstMip, 1, (uint32)firstSlice, (uint32)numSlice, false);
	return true;
}

CachedFBODeko3D::CachedFBODeko3D(uint64 key) : LatteCachedFBO(key)
{
	for (int i = 0; i < 8; i++)
	{
		auto* view = (LatteTextureViewDeko3D*)colorBuffer[i].texture;
		if (!view || !view->GetTargetView(targets[i]))
			continue;
		targetMask |= 1u << i;
		latte_format_choice choice;
		latte_format_choose((uint32)view->format, 0, dk_format_caps(), &choice);
		vkFormat[i] = (VkFormat)choice.vk_format;
	}
	if (auto* view = (LatteTextureViewDeko3D*)depthBuffer.texture)
		hasDepth = view->GetTargetView(depth);
}

LatteTextureReadbackInfoDeko3D::LatteTextureReadbackInfoDeko3D(RendererDeko3D* r, LatteTextureView* textureView)
	: LatteTextureReadbackInfo(textureView, textureView->firstMip), m_r(r)
{
	// started here, so that one the block has no room for is never made
	// (texture_createReadback's nullptr): StartTransfer has nothing to do
	auto* base = (LatteTextureDeko3D*)textureView->baseTexture;
	dk_readback_start(r->GetDevice(), r->GetReadbacks(), &m_read, &base->GetTexture(), (uint32)m_firstMip, (uint32)m_firstSlice);
}

LatteTextureReadbackInfoDeko3D::~LatteTextureReadbackInfoDeko3D()
{
	dk_readback_release(m_r->GetDevice(), m_r->GetReadbacks(), &m_read);
}

bool LatteTextureReadbackInfoDeko3D::IsFinished()
{
	return m_data || dk_readback_ready(m_r->GetDevice(), &m_read);
}

void LatteTextureReadbackInfoDeko3D::ForceFinish()
{
	uint32_t pitch = 0;
	if (!m_data)
	{
		m_data = (const uint8*)dk_readback_data(m_r->GetDevice(), m_r->GetReadbacks(), &m_read, &pitch, true);
		if (m_data)
			m_rowPitch = pitch;
	}
}

uint8* LatteTextureReadbackInfoDeko3D::GetData()
{
	// asked for once finished (or forced): waits on nothing then
	ForceFinish();
	return (uint8*)m_data;
}

bool LatteQueryObjectDeko3D::getResult(uint64& numSamplesPassed)
{
	uint64_t n = 0;
	if (m_query == ~0u)
	{
		numSamplesPassed = 0;
		return true;
	}
	if (!dk_query_result(&m_r->GetBuffers(), m_query, &n))
		return false;
	numSamplesPassed = n;
	return true;
}

void LatteQueryObjectDeko3D::begin()
{
	if (m_query != ~0u)
		dk_query_begin(&m_r->GetBuffers(), m_query);
}

void LatteQueryObjectDeko3D::end()
{
	if (m_query != ~0u)
		dk_query_end(&m_r->GetBuffers(), m_query);
}
