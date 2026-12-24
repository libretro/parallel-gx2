#pragma once

#include "Cafe/HW/Latte/Core/LatteTexture.h"
#include "Cafe/HW/Latte/Core/LatteTextureView.h"
#include "Cafe/HW/Latte/LegacyShaderDecompiler/LatteDecompiler.h"
#include "Cafe/HW/Latte/Core/LatteCachedFBO.h"
#include "Cafe/HW/Latte/Core/LatteTextureReadbackInfo.h"
#include "Cafe/HW/Latte/Core/LatteQueryObject.h"
#include "Cafe/HW/Latte/Renderer/Deko3D/dk_texture.h"
#include <vulkan/vulkan.h>
#include "util/helpers/PoolNew.h"

class RendererDeko3D;

// The deko3d renderer's objects for the core's: textures (an image made at
// creation, dk_texture), their views (a DkImageView, and the image
// descriptor of a sampled one, written the first time it is asked for and
// kept with the view), framebuffers (their targets' views gathered at
// creation), reads of textures (dk_readback) and occlusion queries (from the
// pool in dk_buffers).

class LatteTextureDeko3D : public LatteTexture
{
public:
	LatteTextureDeko3D(RendererDeko3D* r, Latte::E_DIM dim, MPTR physAddress, MPTR physMipAddress, Latte::E_GX2SURFFMT format,
		uint32 width, uint32 height, uint32 depth, uint32 pitch, uint32 mipLevels, uint32 swizzle, Latte::E_HWTILEMODE tileMode,
		bool isDepth);
	~LatteTextureDeko3D() override;

	void AllocateOnHost() override {}

	dk_texture& GetTexture() { return m_texture; }
	bool m_isAlternateFormat{};

protected:
	LatteTextureView* CreateView(Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip, sint32 mipCount, sint32 firstSlice,
		sint32 sliceCount) override;

private:
	RendererDeko3D* m_r;
	dk_texture m_texture{};
};

class LatteTextureViewDeko3D : public LatteTextureView
{
public:
	LatteTextureViewDeko3D(RendererDeko3D* r, LatteTextureDeko3D* texture, Latte::E_DIM dim, Latte::E_GX2SURFFMT format, sint32 firstMip,
		sint32 mipCount, sint32 firstSlice, sint32 sliceCount);
	~LatteTextureViewDeko3D() override;

	LatteTextureDeko3D* GetBase() const { return (LatteTextureDeko3D*)baseTexture; }
	// the image descriptor of the view as sampled: written the first time,
	// ~0 where the texture was not made or the set is full
	uint32 GetDescriptor();
	// the view as a render target (its first mip and slices): false where
	// the texture was not made
	bool GetTargetView(DkImageView& out);

private:
	RendererDeko3D* m_r;
	DkImageFormat m_viewFormat; // DkImageFormat_None: the texture's own
	uint32 m_descriptor = ~0u;
};

class CachedFBODeko3D : public LatteCachedFBO
{
public:
	CachedFBODeko3D(uint64 key);

	DkImageView targets[8]{};
	uint32 targetMask{};
	DkImageView depth{};
	bool hasDepth{};
	// each colour target's host format as Vulkan names it, for the blend
	// state VulkanPipelineKey_Blend reads (VK_FORMAT_UNDEFINED where none)
	VkFormat vkFormat[8]{};
};

class LatteTextureReadbackInfoDeko3D : public LatteTextureReadbackInfo, public PoolNew<LatteTextureReadbackInfoDeko3D, 64>
{
public:
	LatteTextureReadbackInfoDeko3D(RendererDeko3D* r, LatteTextureView* textureView);
	bool Started() const { return m_read.started; }
	~LatteTextureReadbackInfoDeko3D() override;

	void StartTransfer() override {}
	bool IsFinished() override;
	void ForceFinish() override;
	uint8* GetData() override;

private:
	RendererDeko3D* m_r;
	dk_readback m_read{};
	const uint8* m_data{};
};

class LatteQueryObjectDeko3D : public LatteQueryObject
{
public:
	LatteQueryObjectDeko3D(RendererDeko3D* r, uint32 query) : m_r(r), m_query(query) {}

	bool getResult(uint64& numSamplesPassed) override;
	void begin() override;
	void end() override;

	uint32 GetQuery() const { return m_query; }

private:
	RendererDeko3D* m_r;
	uint32 m_query;
};
