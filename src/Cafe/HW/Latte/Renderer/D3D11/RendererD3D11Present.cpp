#include "Cafe/HW/Latte/Renderer/D3D11/RendererD3D11.h"
#include "Cafe/HW/Latte/Renderer/D3D11/LatteTextureD3D11.h"
#include "Cafe/HW/Latte/Core/LatteTexture.h"
#include "libretro/LibretroDRC.h"

// Presentation, as the Vulkan renderer's in the core: the TV and GamePad
// pictures are blitted into a composite of the output size, which keeps
// what a screen last showed until the game scans out to it again, and is
// cleared only where it is new or the screens move in it. At the swap the
// composite goes into the frontend's texture for the sync index - made
// once the frontend is done with it, waited for without the context - and
// is handed over; retro_run hands the frame on.

void RendererD3D11::CreatePresentationImage(uint32 width, uint32 height)
{
	d3d11_texture_free(&m_composite);
	m_presentWidth = m_presentHeight = 0;
	if (!d3d11_texture_make(m_d, &m_composite, D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 1, 1, 1))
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

void RendererD3D11::DrawBackbufferQuad(LatteTextureView* texView, RendererOutputShader* shader, bool useLinearTexFilter,
	sint32 imageX, sint32 imageY, sint32 imageWidth, sint32 imageHeight, bool padView, bool clearBackground)
{
	if (!LibretroDRC_ShouldRenderScreen(padView) || !texView || !m_composite.resource)
		return;
	auto* base = (LatteTextureD3D11*)texView->baseTexture;
	if (!base->GetTexture().resource)
		return;
	EnsureContext();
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
		d3d11_texture_clear_color(m_d, &m_composite, 0, 0, black);
		LibretroDRC_NotePresentClear();
		m_presentArrangement = arrangement;
	}
	int dx = 0, dy = 0, dw = (int)m_presentWidth, dh = (int)m_presentHeight;
	LibretroDRC_ComputeViewport(padView, (int)m_presentWidth, (int)m_presentHeight, dx, dy, dw, dh);
	if (dw > 0 && dh > 0 && d3d11_copy_blit(m_copy, &m_composite, (uint32)dx, (uint32)dy, (uint32)dw, (uint32)dh, &base->GetTexture(),
			(uint32)srcWidth, (uint32)srcHeight, true))
	{
		m_presentHasContent = true;
		m_framePending = true;
	}
}

void RendererD3D11::SwapBuffers(bool swapTV, bool swapDRC)
{
	if (m_framePending && m_present)
	{
		m_framePending = false;
		// the frontend's texture for this sync index, once it is done with
		// it: waited for without the context, which it may need meanwhile
		ReleaseContext();
		d3d11_texture* target = d3d11_present_target(m_present, m_presentWidth, m_presentHeight, DXGI_FORMAT_R8G8B8A8_UNORM);
		EnsureContext();
		if (target)
		{
			d3d11_device_context(m_d)->CopyResource(target->resource, m_composite.resource);
			d3d11_present_hand_over(m_present);
		}
		d3d11_device_context(m_d)->Flush();
		ReleaseContext();
		extern void libretro_signal_frame_ready(uint32_t width, uint32_t height);
		libretro_signal_frame_ready(m_presentWidth, m_presentHeight);
	}
	else
		ReleaseContext();
	// parked until the frontend asks for the next frame, the TV's swap only
	if (swapTV)
	{
		extern void libretro_frame_gate_wait();
		libretro_frame_gate_wait();
	}
}
