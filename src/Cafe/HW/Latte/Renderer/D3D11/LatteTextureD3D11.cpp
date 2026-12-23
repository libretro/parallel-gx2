#include "Cafe/HW/Latte/Renderer/D3D11/LatteTextureD3D11.h"
#include "Cafe/HW/Latte/Renderer/D3D11/RendererD3D11.h"
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_buffer.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"

static enum d3d11_dim DimOf(Latte::E_DIM dim)
{
	switch (dim)
	{
	case Latte::E_DIM::DIM_1D:
		return D3D11_DIM_1D;
	case Latte::E_DIM::DIM_2D_ARRAY:
		return D3D11_DIM_2D_ARRAY;
	case Latte::E_DIM::DIM_3D:
		return D3D11_DIM_3D;
	case Latte::E_DIM::DIM_CUBEMAP:
		return D3D11_DIM_CUBE_ARRAY;
	default:
		// 2D, and 2D MSAA as the other renderers hold it: one sample
		return D3D11_DIM_2D;
	}
}

LatteTextureD3D11::LatteTextureD3D11(RendererD3D11* r, Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress,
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
		!d3d11_texture_make(r->GetDevice(), &m_texture, DimOf(dim), dxgi, (uint32_t)w, (uint32_t)h, (uint32_t)d,
			(uint32_t)std::max<sint32>(1, mipLevels), 1))
		cemuLog_log(LogType::Force, "Direct3D 11: texture {}x{}x{} of format {:04x} not made", w, h, d, (uint32)format);
}

LatteTextureD3D11::~LatteTextureD3D11()
{
	// views the core still holds go with the texture first (~LatteTexture),
	// before their Direct3D views go here
	d3d11_texture_free(&m_texture);
}

LatteTextureView* LatteTextureD3D11::CreateView(Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount,
	sint32 firstSlice, sint32 sliceCount)
{
	cemu_assert_debug(mipCount > 0 && sliceCount > 0);
	return new LatteTextureViewD3D11(m_r, this, dim, format, firstMip, mipCount, firstSlice, sliceCount);
}

LatteTextureViewD3D11::LatteTextureViewD3D11(RendererD3D11* r, LatteTextureD3D11* texture, Latte::E_DIM dim,
	Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount, sint32 firstSlice, sint32 sliceCount)
	: LatteTextureView(texture, firstMip, mipCount, firstSlice, sliceCount, dim, format), m_r(r), m_viewFormat(DXGI_FORMAT_UNKNOWN)
{
	// a view in another format of the texture's family is made in it; one
	// of another family (which Direct3D cannot view) reads the texture's own
	if (format != texture->format && !texture->overwriteInfo.hasFormatOverwrite)
	{
		const DXGI_FORMAT f = r->GetHostFormat(format, texture->isDepth);
		const DXGI_FORMAT own = texture->GetTexture().format;
		if (f != DXGI_FORMAT_UNKNOWN && f != own && d3d11_format_typeless(f) != DXGI_FORMAT_UNKNOWN &&
			d3d11_format_typeless(f) == d3d11_format_typeless(own))
			m_viewFormat = f;
	}
}

ID3D11ShaderResourceView* LatteTextureViewD3D11::GetSRV()
{
	if (!m_srv)
	{
		d3d11_texture& t = GetBase()->GetTexture();
		if (!t.resource)
			return nullptr;
		if (m_viewFormat != DXGI_FORMAT_UNKNOWN)
			m_srv = d3d11_texture_srv_as(m_r->GetDevice(), &t, firstMip, firstSlice, numSlice, m_viewFormat);
		else
			m_srv = d3d11_texture_srv(m_r->GetDevice(), &t, firstMip, numMip, firstSlice, numSlice, false);
	}
	return m_srv;
}

ID3D11RenderTargetView* LatteTextureViewD3D11::GetRTV()
{
	if (!m_rtv)
	{
		d3d11_texture& t = GetBase()->GetTexture();
		if (!t.resource || t.depth_target)
			return nullptr;
		m_rtv = d3d11_texture_rtv_as(m_r->GetDevice(), &t, firstMip, firstSlice, numSlice, m_viewFormat);
	}
	return m_rtv;
}

ID3D11DepthStencilView* LatteTextureViewD3D11::GetDSV()
{
	if (!m_dsv)
	{
		d3d11_texture& t = GetBase()->GetTexture();
		if (!t.resource || !t.depth_target)
			return nullptr;
		m_dsv = d3d11_texture_dsv(m_r->GetDevice(), &t, firstMip, firstSlice, numSlice);
	}
	return m_dsv;
}

CachedFBOD3D11::CachedFBOD3D11(uint64 key) : LatteCachedFBO(key)
{
	for (int i = 0; i < 8; i++)
	{
		auto* view = (LatteTextureViewD3D11*)colorBuffer[i].texture;
		if (!view)
			continue;
		rtv[i] = view->GetRTV();
		rtResource[i] = rtv[i] ? view->GetBase()->GetTexture().resource : nullptr;
		latte_format_choice choice;
		latte_format_choose((uint32)view->format, 0, RendererD3D11::GetInstance()->GetFormatCaps(), &choice);
		vkFormat[i] = (VkFormat)choice.vk_format;
	}
	if (auto* view = (LatteTextureViewD3D11*)depthBuffer.texture)
	{
		dsv = view->GetDSV();
		dsResource = dsv ? view->GetBase()->GetTexture().resource : nullptr;
	}
}

LatteTextureReadbackInfoD3D11::LatteTextureReadbackInfoD3D11(RendererD3D11* r, LatteTextureView* textureView)
	: LatteTextureReadbackInfo(textureView, textureView->firstMip), m_r(r)
{
	m_read.slot = -1;
	// started here, so that one the pool has no room for is never made
	// (texture_createReadback's nullptr): StartTransfer has nothing to do
	auto* base = (LatteTextureD3D11*)textureView->baseTexture;
	m_started = d3d11_readback_start(r->GetCopy(), &m_read, &base->GetTexture(), m_firstMip, m_firstSlice);
}

LatteTextureReadbackInfoD3D11::~LatteTextureReadbackInfoD3D11()
{
	if (m_started)
	{
		m_r->EnsureContext();
		d3d11_readback_release(m_r->GetCopy(), &m_read);
	}
}

void LatteTextureReadbackInfoD3D11::StartTransfer()
{
}

bool LatteTextureReadbackInfoD3D11::IsFinished()
{
	m_r->EnsureContext();
	return m_data || d3d11_readback_ready(m_r->GetCopy(), &m_read);
}

void LatteTextureReadbackInfoD3D11::ForceFinish()
{
	uint32_t pitch = 0;
	if (!m_data)
	{
		m_r->EnsureContext();
		m_data = (const uint8*)d3d11_readback_data(m_r->GetCopy(), &m_read, &pitch, true);
		if (m_data)
			m_rowPitch = pitch;
	}
}

uint8* LatteTextureReadbackInfoD3D11::GetData()
{
	// asked for once finished (or forced): waits on nothing then
	ForceFinish();
	return (uint8*)m_data;
}

bool LatteQueryObjectD3D11::getResult(uint64& numSamplesPassed)
{
	uint64_t n = 0;
	if (m_query == ~0u)
	{
		numSamplesPassed = 0;
		return true;
	}
	m_r->EnsureContext();
	if (!d3d11_query_result(&m_r->GetBuffers(), m_query, &n))
		return false;
	numSamplesPassed = n;
	return true;
}

void LatteQueryObjectD3D11::begin()
{
	m_r->EnsureContext();
	if (m_query != ~0u)
		d3d11_query_begin(&m_r->GetBuffers(), m_query);
}

void LatteQueryObjectD3D11::end()
{
	m_r->EnsureContext();
	if (m_query != ~0u)
		d3d11_query_end(&m_r->GetBuffers(), m_query);
}
