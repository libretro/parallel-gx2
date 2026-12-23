#include "Cafe/HW/Latte/Renderer/D3D12/LatteTextureD3D12.h"
#include "Cafe/HW/Latte/Renderer/D3D12/RendererD3D12.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"

static enum d3d12_dim DimOf(Latte::E_DIM dim)
{
	switch (dim)
	{
	case Latte::E_DIM::DIM_1D:
		return D3D12_DIM_1D;
	case Latte::E_DIM::DIM_2D_ARRAY:
		return D3D12_DIM_2D_ARRAY;
	case Latte::E_DIM::DIM_3D:
		return D3D12_DIM_3D;
	case Latte::E_DIM::DIM_CUBEMAP:
		return D3D12_DIM_CUBE_ARRAY;
	default:
		// 2D, and 2D MSAA as the other renderers hold it: one sample
		return D3D12_DIM_2D;
	}
}

LatteTextureD3D12::LatteTextureD3D12(RendererD3D12* r, Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress,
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
	const DXGI_FORMAT dxgi = r->GetHostFormat(format, isDepth, &m_isAlternateFormat);
	if (dxgi == DXGI_FORMAT_UNKNOWN ||
		!d3d12_texture_make(r->GetDevice(), &m_texture, DimOf(dim), dxgi, (uint32_t)w, (uint32_t)h, (uint32_t)d,
			(uint32_t)std::max<sint32>(1, mipLevels), D3D12_TEXTURE_TARGET))
		cemuLog_log(LogType::Force, "Direct3D 12: texture {}x{}x{} of format {:04x} not made", w, h, d, (uint32)format);
}

LatteTextureD3D12::~LatteTextureD3D12()
{
	// views the core still holds go with the texture first (~LatteTexture),
	// before their descriptors go here; the resource once the GPU is done
	d3d12_texture_free(m_r->GetDevice(), &m_texture);
}

LatteTextureView* LatteTextureD3D12::CreateView(Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount,
	sint32 firstSlice, sint32 sliceCount)
{
	cemu_assert_debug(mipCount > 0 && sliceCount > 0);
	return new LatteTextureViewD3D12(m_r, this, dim, format, firstMip, mipCount, firstSlice, sliceCount);
}

LatteTextureViewD3D12::LatteTextureViewD3D12(RendererD3D12* r, LatteTextureD3D12* texture, Latte::E_DIM dim,
	Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount, sint32 firstSlice, sint32 sliceCount)
	: LatteTextureView(texture, firstMip, mipCount, firstSlice, sliceCount, dim, format), m_r(r), m_viewFormat(DXGI_FORMAT_UNKNOWN)
{
	// a view in another format of the texture's family is made in it; one
	// of another family (which Direct3D cannot view) reads the texture's own
	if (format != texture->format && !texture->overwriteInfo.hasFormatOverwrite)
	{
		const DXGI_FORMAT f = r->GetHostFormat(format, texture->isDepth);
		const DXGI_FORMAT own = texture->GetTexture().format;
		if (f != DXGI_FORMAT_UNKNOWN && f != own && dxgi_format_typeless(f) != DXGI_FORMAT_UNKNOWN &&
			dxgi_format_typeless(f) == dxgi_format_typeless(own))
			m_viewFormat = f;
	}
}

D3D12_CPU_DESCRIPTOR_HANDLE LatteTextureViewD3D12::GetSRV()
{
	if (!m_srv.ptr)
	{
		d3d12_texture& t = GetBase()->GetTexture();
		if (!t.resource)
			return m_srv;
		if (m_viewFormat != DXGI_FORMAT_UNKNOWN)
			m_srv = d3d12_texture_srv_as(m_r->GetDevice(), &t, firstMip, firstSlice, numSlice, m_viewFormat);
		else
			m_srv = d3d12_texture_srv(m_r->GetDevice(), &t, firstMip, numMip, firstSlice, numSlice, false);
	}
	return m_srv;
}

D3D12_CPU_DESCRIPTOR_HANDLE LatteTextureViewD3D12::GetRTV()
{
	if (!m_rtv.ptr)
	{
		d3d12_texture& t = GetBase()->GetTexture();
		if (!t.resource || dxgi_format_is_depth(t.format))
			return m_rtv;
		m_rtv = d3d12_texture_rtv_as(m_r->GetDevice(), &t, firstMip, firstSlice, numSlice, m_viewFormat);
	}
	return m_rtv;
}

D3D12_CPU_DESCRIPTOR_HANDLE LatteTextureViewD3D12::GetDSV()
{
	if (!m_dsv.ptr)
	{
		d3d12_texture& t = GetBase()->GetTexture();
		if (!t.resource || !dxgi_format_is_depth(t.format))
			return m_dsv;
		m_dsv = d3d12_texture_dsv(m_r->GetDevice(), &t, firstMip, firstSlice, numSlice);
	}
	return m_dsv;
}

DXGI_FORMAT LatteTextureViewD3D12::GetTargetFormat() const
{
	const d3d12_texture& t = GetBase()->GetTexture();
	if (dxgi_format_is_depth(t.format))
		return dxgi_format_depth_view(t.format);
	return m_viewFormat != DXGI_FORMAT_UNKNOWN ? m_viewFormat : t.format;
}

void LatteTextureViewD3D12::Transition(D3D12_RESOURCE_STATES to)
{
	d3d12_texture& t = GetBase()->GetTexture();
	if (!t.resource)
		return;
	if (t.dim == D3D12_DIM_3D)
		d3d12_texture_transition(m_r->GetDevice(), &t, firstMip, numMip, 0, 1, to);
	else
		d3d12_texture_transition(m_r->GetDevice(), &t, firstMip, numMip, firstSlice, numSlice, to);
}

CachedFBOD3D12::CachedFBOD3D12(uint64 key) : LatteCachedFBO(key)
{
	for (int i = 0; i < 8; i++)
	{
		auto* view = (LatteTextureViewD3D12*)colorBuffer[i].texture;
		if (!view)
			continue;
		rtv[i] = view->GetRTV();
		if (!rtv[i].ptr)
			continue;
		rtView[i] = view;
		rtFormat[i] = view->GetTargetFormat();
		latte_format_choice choice;
		latte_format_choose((uint32)view->format, 0, RendererD3D12::GetInstance()->GetFormatCaps(), &choice);
		vkFormat[i] = (VkFormat)choice.vk_format;
	}
	if (auto* view = (LatteTextureViewD3D12*)depthBuffer.texture)
	{
		dsv = view->GetDSV();
		if (dsv.ptr)
		{
			dsView = view;
			dsFormat = view->GetTargetFormat();
		}
	}
}

LatteTextureReadbackInfoD3D12::LatteTextureReadbackInfoD3D12(RendererD3D12* r, LatteTextureView* textureView)
	: LatteTextureReadbackInfo(textureView, textureView->firstMip), m_r(r)
{
	m_read.slot = -1;
	// started here, so that one the pool has no room for is never made
	// (texture_createReadback's nullptr): StartTransfer has nothing to do
	auto* base = (LatteTextureD3D12*)textureView->baseTexture;
	m_started = d3d12_readback_start(r->GetDevice(), &r->GetReadbacks(), &m_read, &base->GetTexture(), m_firstMip, m_firstSlice);
}

LatteTextureReadbackInfoD3D12::~LatteTextureReadbackInfoD3D12()
{
	if (m_started)
		d3d12_readback_release(&m_r->GetReadbacks(), &m_read);
}

bool LatteTextureReadbackInfoD3D12::IsFinished()
{
	return m_data || d3d12_readback_ready(m_r->GetDevice(), &m_read);
}

void LatteTextureReadbackInfoD3D12::ForceFinish()
{
	uint32_t pitch = 0;
	if (!m_data)
	{
		m_data = (const uint8*)d3d12_readback_data(m_r->GetDevice(), &m_r->GetReadbacks(), &m_read, &pitch, true);
		if (m_data)
			m_rowPitch = pitch;
	}
}

uint8* LatteTextureReadbackInfoD3D12::GetData()
{
	// asked for once finished (or forced): waits on nothing then
	ForceFinish();
	return (uint8*)m_data;
}

bool LatteQueryObjectD3D12::getResult(uint64& numSamplesPassed)
{
	uint64_t n = 0;
	if (m_query == ~0u)
	{
		numSamplesPassed = 0;
		return true;
	}
	if (!d3d12_query_result(&m_r->GetBuffers(), m_query, &n))
		return false;
	numSamplesPassed = n;
	return true;
}

void LatteQueryObjectD3D12::begin()
{
	if (m_query != ~0u)
		d3d12_query_begin(&m_r->GetBuffers(), m_query);
}

void LatteQueryObjectD3D12::end()
{
	if (m_query != ~0u)
		d3d12_query_end(&m_r->GetBuffers(), m_query);
}
