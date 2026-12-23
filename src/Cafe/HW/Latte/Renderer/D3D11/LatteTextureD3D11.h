#pragma once

#include "Cafe/HW/Latte/Core/LatteTexture.h"
#include "Cafe/HW/Latte/Core/LatteTextureView.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "Cafe/HW/Latte/Core/LatteCachedFBO.h"
#include "Cafe/HW/Latte/Core/LatteTextureReadbackInfo.h"
#include "Cafe/HW/Latte/Core/LatteQueryObject.h"
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_device.h"
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_copy.h"
#include <vulkan/vulkan.h>
#include "util/helpers/PoolNew.h"

class RendererD3D11;

// The Direct3D 11 renderer's objects for the core's: textures (made at
// creation, d3d11_texture), their views (Direct3D views made the first time
// they are asked for and kept with the texture), framebuffers (their target
// views gathered at creation), reads of textures (d3d11_readback) and
// occlusion queries (from the pool in d3d11_buffers).

class LatteTextureD3D11 : public LatteTexture
{
public:
	LatteTextureD3D11(RendererD3D11* r, Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress, Latte::E_GX2SURFFMT format,
		uint32 width, uint32 height, uint32 depth, uint32 pitch, uint32 mipLevels, uint32 swizzle, Latte::E_HWTILEMODE tileMode,
		bool isDepth);
	~LatteTextureD3D11() override;

	void AllocateOnHost() override {}

	d3d11_texture& GetTexture() { return m_texture; }
	bool m_isAlternateFormat{};

protected:
	LatteTextureView* CreateView(Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount, sint32 firstSlice,
		sint32 sliceCount) override;

private:
	RendererD3D11* m_r;
	d3d11_texture m_texture{};
};

class LatteTextureViewD3D11 : public LatteTextureView
{
public:
	LatteTextureViewD3D11(RendererD3D11* r, LatteTextureD3D11* texture, Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip,
		sint32 mipCount, sint32 firstSlice, sint32 sliceCount);

	LatteTextureD3D11* GetBase() const { return (LatteTextureD3D11*)baseTexture; }
	// made the first time each is asked for, kept with the texture
	ID3D11ShaderResourceView* GetSRV();
	ID3D11RenderTargetView* GetRTV();
	ID3D11DepthStencilView* GetDSV();

private:
	RendererD3D11* m_r;
	DXGI_FORMAT m_viewFormat; // DXGI_FORMAT_UNKNOWN: the texture's own
	ID3D11ShaderResourceView* m_srv{};
	ID3D11RenderTargetView* m_rtv{};
	ID3D11DepthStencilView* m_dsv{};
};

class CachedFBOD3D11 : public LatteCachedFBO
{
public:
	CachedFBOD3D11(uint64 key);

	ID3D11RenderTargetView* rtv[8]{};
	ID3D11Resource* rtResource[8]{};
	ID3D11DepthStencilView* dsv{};
	ID3D11Resource* dsResource{};
	// each colour target's host format as Vulkan names it, for the blend
	// state VulkanPipelineKey_Blend reads (VK_FORMAT_UNDEFINED where none)
	VkFormat vkFormat[8]{};
};

class LatteTextureReadbackInfoD3D11 : public LatteTextureReadbackInfo, public PoolNew<LatteTextureReadbackInfoD3D11, 64>
{
public:
	LatteTextureReadbackInfoD3D11(RendererD3D11* r, LatteTextureView* textureView);
	bool Started() const { return m_started; }
	~LatteTextureReadbackInfoD3D11() override;

	void StartTransfer() override;
	bool IsFinished() override;
	void ForceFinish() override;
	uint8* GetData() override;

private:
	RendererD3D11* m_r;
	d3d11_readback m_read{};
	const uint8* m_data{};
	bool m_started{};
};

class LatteQueryObjectD3D11 : public LatteQueryObject
{
public:
	LatteQueryObjectD3D11(RendererD3D11* r, uint32 query) : m_r(r), m_query(query) {}

	bool getResult(uint64& numSamplesPassed) override;
	void begin() override;
	void end() override;

	uint32 GetQuery() const { return m_query; }

private:
	RendererD3D11* m_r;
	uint32 m_query;
};
