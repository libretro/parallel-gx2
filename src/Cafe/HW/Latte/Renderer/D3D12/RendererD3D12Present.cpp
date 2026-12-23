#include "Cafe/HW/Latte/Renderer/D3D12/RendererD3D12.h"
#include "Cafe/HW/Latte/Renderer/D3D12/LatteTextureD3D12.h"
#include "Cafe/HW/Latte/Core/LatteTexture.h"
#include "libretro/LibretroDRC.h"
#include "Cafe/HW/Latte/Renderer/upscaler.h"

// Presentation, as the Vulkan renderer's in the core: the TV and GamePad
// pictures are blitted into a composite of the output size, which keeps
// what a screen last showed until the game scans out to it again, and is
// cleared only where it is new or the screens move in it. At the swap the
// composite is copied into the next of the frames the frontend is given,
// which is published with the fence value of its submit; retro_run shows
// it (d3d12_present_show) and hands the frame on.

void RendererD3D12::CreatePresentationImage(uint32 width, uint32 height)
{
	d3d12_texture_free(m_d, &m_composite);
	m_presentWidth = m_presentHeight = 0;
	if (!d3d12_texture_make(m_d, &m_composite, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 1, 1, D3D12_TEXTURE_TARGET))
	{
		cemuLog_log(LogType::Force, "Direct3D 11: the {}x{} presentation image was not made", width, height);
		return;
	}
	m_presentWidth = width;
	m_presentHeight = height;
	m_presentArrangement = {};
}

// Vulkan's UpdatePresentationImageSize: the output follows the screen whose
// picture it shows (a resolution pack's size)
static void PresentSizeFor(bool padView, uint32& width, uint32& height)
{
	if (!padView && !LatteTexture_graphicPackSetsResolution())
		LibretroDRC_DefaultOutputSize(width, height);
	if (LibretroDRC_Layout() == LibretroScreenLayout::BothScreens)
	{
		LibretroDRC_NoteScreenSize(padView, width, height);
		LibretroDRC_PackedSize(width, height);
	}
}

void RendererD3D12::DrawBackbufferQuad(LatteTextureView* texView, RendererOutputShader* shader, bool useLinearTexFilter,
	sint32 imageX, sint32 imageY, sint32 imageWidth, sint32 imageHeight, bool padView, bool clearBackground)
{
	if (!LibretroDRC_ShouldRenderScreen(padView) || !texView || !m_composite.resource)
		return;
	auto* base = (LatteTextureD3D12*)texView->baseTexture;
	if (!base->GetTexture().resource)
		return;
	sint32 srcWidth, srcHeight;
	base->GetEffectiveSize(srcWidth, srcHeight, 0);
	if (LibretroDRC_OutputFollowsScreen(padView))
	{
		constexpr uint32 maxWidth = 1280 * 4, maxHeight = (720 + 480) * 4;
		uint32 w = (uint32)srcWidth, h = (uint32)srcHeight;
		PresentSizeFor(padView, w, h);
		if (w >= 16 && h >= 16 && w <= maxWidth && h <= maxHeight && (w != m_presentWidth || h != m_presentHeight))
		{
			cemuLog_log(LogType::Force, "Direct3D 11: the {} picture is {}x{}; presenting at {}x{}", padView ? "GamePad" : "TV",
				srcWidth, srcHeight, w, h);
			CreatePresentationImage(w, h);
			if (!m_composite.resource)
				return;
		}
	}
	const std::array<int, 10> arrangement = LibretroDRC_Arrangement((int)m_presentWidth, (int)m_presentHeight);
	if (arrangement != m_presentArrangement)
	{
		static const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		d3d12_texture_clear_color(m_d, &m_composite, 0, 0, black);
		LibretroDRC_NotePresentClear();
		m_presentArrangement = arrangement;
	}
	// the temporal upscaler takes the TV's picture where it is all the
	// frontend is shown (upscaler.h)
	if (!padView && m_motion)
		Upscaler_Present(base, !LibretroDRC_ShouldRenderScreen(true) && m_presentWidth == (uint32)srcWidth
			&& m_presentHeight == (uint32)srcHeight);
	int dx = 0, dy = 0, dw = (int)m_presentWidth, dh = (int)m_presentHeight;
	LibretroDRC_ComputeViewport(padView, (int)m_presentWidth, (int)m_presentHeight, dx, dy, dw, dh);
	if (dw > 0 && dh > 0 && d3d12_copy_blit(m_copy, &m_composite, (uint32)dx, (uint32)dy, (uint32)dw, (uint32)dh, &base->GetTexture(),
			(uint32)srcWidth, (uint32)srcHeight, true))
	{
		m_presentHasContent = true;
		m_framePending = true;
	}
}

void RendererD3D12::SwapBuffers(bool swapTV, bool swapDRC)
{
	// the upscaler's frame ends with the TV's (upscaler.h): one that handed
	// nothing over still chooses its scene and keeps its draws
	if (m_motion && swapTV)
	{
		if (!m_motionSubmitted)
			upscaler_end_frame();
		Upscaler_BeginFrame();
	}
	if (m_framePending && m_present)
	{
		m_framePending = false;
		// the next of the frontend's frames, the composite copied in,
		// published with its submit's fence value: never waited for
		d3d12_texture* target = d3d12_present_target(m_present, m_presentWidth, m_presentHeight, DXGI_FORMAT_R8G8B8A8_UNORM);
		if (target)
		{
			d3d12_texture_copy(m_d, target, 0, 0, 0, 0, &m_composite, 0, 0, 0, 0, m_presentWidth, m_presentHeight);
			d3d12_present_hand_over(m_present);
		}
		else
			d3d12_device_submit(m_d);
		extern void libretro_signal_frame_ready(uint32_t width, uint32_t height);
		libretro_signal_frame_ready(m_presentWidth, m_presentHeight);
	}
	else
		d3d12_device_submit(m_d);
	// parked until the frontend asks for the next frame, the TV's swap only
	if (swapTV)
	{
		extern void libretro_frame_gate_wait();
		libretro_frame_gate_wait();
	}
}
