#pragma once

#include "Cafe/HW/Latte/Core/LatteTexture.h"
#include "Cafe/HW/Latte/Core/LatteTextureView.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "Cafe/HW/Latte/Core/LatteCachedFBO.h"
#include "Cafe/HW/Latte/Core/LatteTextureReadbackInfo.h"
#include "Cafe/HW/Latte/Core/LatteQueryObject.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_texture.h"
#include <vulkan/vulkan.h>
#include "util/helpers/PoolNew.h"

class RendererD3D12;

// The Direct3D 12 renderer's objects for the core's: textures (made at
// creation, d3d12_texture), their views (descriptors made the first time
// they are asked for and kept with the texture), framebuffers (their target
// views and formats gathered at creation), reads of textures (from the
// renderer's readback pool) and occlusion queries (from the heap in
// d3d12_buffers).

class LatteTextureD3D12 : public LatteTexture
{
public:
	LatteTextureD3D12(RendererD3D12* r, Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress, Latte::E_GX2SURFFMT format,
		uint32 width, uint32 height, uint32 depth, uint32 pitch, uint32 mipLevels, uint32 swizzle, Latte::E_HWTILEMODE tileMode,
		bool isDepth);
	~LatteTextureD3D12() override;

	void AllocateOnHost() override {}

	d3d12_texture& GetTexture() { return m_texture; }
	bool m_isAlternateFormat{};

protected:
	LatteTextureView* CreateView(Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount, sint32 firstSlice,
		sint32 sliceCount) override;

private:
	RendererD3D12* m_r;
	d3d12_texture m_texture{};
};

class LatteTextureViewD3D12 : public LatteTextureView
{
public:
	LatteTextureViewD3D12(RendererD3D12* r, LatteTextureD3D12* texture, Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip,
		sint32 mipCount, sint32 firstSlice, sint32 sliceCount);

	LatteTextureD3D12* GetBase() const { return (LatteTextureD3D12*)baseTexture; }
	// made the first time each is asked for, kept with the texture: ptr 0
	// where there is none
	D3D12_CPU_DESCRIPTOR_HANDLE GetSRV();
	D3D12_CPU_DESCRIPTOR_HANDLE GetRTV();
	D3D12_CPU_DESCRIPTOR_HANDLE GetDSV();
	// the format a render target view writes
	DXGI_FORMAT GetTargetFormat() const;
	// its subresources moved to @to
	void Transition(D3D12_RESOURCE_STATES to);

private:
	RendererD3D12* m_r;
	DXGI_FORMAT m_viewFormat; // DXGI_FORMAT_UNKNOWN: the texture's own
	D3D12_CPU_DESCRIPTOR_HANDLE m_srv{}, m_rtv{}, m_dsv{};
};

class CachedFBOD3D12 : public LatteCachedFBO
{
public:
	CachedFBOD3D12(uint64 key);

	D3D12_CPU_DESCRIPTOR_HANDLE rtv[8]{};
	DXGI_FORMAT rtFormat[8]{};
	LatteTextureViewD3D12* rtView[8]{};
	D3D12_CPU_DESCRIPTOR_HANDLE dsv{};
	DXGI_FORMAT dsFormat{};
	LatteTextureViewD3D12* dsView{};
	// each colour target's host format as Vulkan names it, for the blend
	// state VulkanPipelineKey_Blend reads (VK_FORMAT_UNDEFINED where none)
	VkFormat vkFormat[8]{};
};

class LatteTextureReadbackInfoD3D12 : public LatteTextureReadbackInfo, public PoolNew<LatteTextureReadbackInfoD3D12, 64>
{
public:
	LatteTextureReadbackInfoD3D12(RendererD3D12* r, LatteTextureView* textureView);
	bool Started() const { return m_started; }
	~LatteTextureReadbackInfoD3D12() override;

	void StartTransfer() override {}
	bool IsFinished() override;
	void ForceFinish() override;
	uint8* GetData() override;

private:
	RendererD3D12* m_r;
	d3d12_readback m_read{};
	const uint8* m_data{};
	bool m_started{};
};

class LatteQueryObjectD3D12 : public LatteQueryObject
{
public:
	LatteQueryObjectD3D12(RendererD3D12* r, uint32 query) : m_r(r), m_query(query) {}

	bool getResult(uint64& numSamplesPassed) override;
	void begin() override;
	void end() override;

	uint32 GetQuery() const { return m_query; }

private:
	RendererD3D12* m_r;
	uint32 m_query;
};
