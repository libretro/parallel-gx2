#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteGpuWake.h"

#include "Cafe/OS/libs/coreinit/coreinit_OSScreen.h"
#include "Cafe/OS/libs/coreinit/os_screen.h"

// The screens' buffers and flips; the sizes and drawing are os_screen.c's

namespace coreinit
{
	void* currentScreenBasePtr[OS_SCREEN_COUNT] = { 0 };

	// the buffer being drawn of a screen that is one
	static bool _screen(uint32 screenIndex, os_screen_t* s)
	{
		if (!os_screen_size(screenIndex, &s->width, &s->height, &s->pitch))
			return false;
		s->base = (uint8*)currentScreenBasePtr[screenIndex];
		return true;
	}

	void OSScreenInit()
	{
		// todo - init VI registers?
	}

	uint32 OSScreenGetBufferSizeEx(uint32 screenIndex)
	{
		return os_screen_buffer_size(screenIndex);
	}

	void _updateCurrentDrawScreen(sint32 screenIndex)
	{
		const uint32 screenDataSize = os_screen_buffer_size(screenIndex) / 2;
		if ((LatteGPUState.osScreen.screen[screenIndex].flipRequestCount & 1) != 0)
			currentScreenBasePtr[screenIndex] = memory_getPointerFromPhysicalOffset(LatteGPUState.osScreen.screen[screenIndex].physPtr + screenDataSize);
		else
			currentScreenBasePtr[screenIndex] = memory_getPointerFromPhysicalOffset(LatteGPUState.osScreen.screen[screenIndex].physPtr);
	}

	void OSScreenSetBufferEx(uint32 screenIndex, uint32 buffer)
	{
		if (screenIndex >= OS_SCREEN_COUNT)
			return;
		LatteGPUState.osScreen.screen[screenIndex].physPtr = buffer;
		_updateCurrentDrawScreen(screenIndex);
	}

	void OSScreenEnableEx(uint32 screenIndex, uint32 isEnabled)
	{
		if (screenIndex >= OS_SCREEN_COUNT)
			return;
		LatteGPUState.osScreen.screen[screenIndex].isEnabled = isEnabled != 0;
		LatteGpuWake_Notify(); // a flip may already be waiting to be shown
	}

	void OSScreenClearBufferEx(uint32 screenIndex, uint32 color)
	{
		os_screen_t s;
		if (_screen(screenIndex, &s))
			os_screen_clear(&s, color);
	}

	void OSScreenFlipBuffersEx(uint32 screenIndex)
	{
		if (screenIndex >= OS_SCREEN_COUNT)
			return;
		LatteGPUState.osScreen.screen[screenIndex].flipRequestCount++;
		LatteGpuWake_Notify(); // the GPU thread shows it, before GX2Init
		_updateCurrentDrawScreen(screenIndex);
	}

	void OSScreenPutPixelEx(uint32 screenIndex, sint32 x, sint32 y, uint32 color)
	{
		os_screen_t s;
		if (_screen(screenIndex, &s))
			os_screen_put_pixel(&s, x, y, color);
	}

	void OSScreenPutFontEx(uint32 screenIndex, sint32 x, sint32 y, const char* str)
	{
		os_screen_t s;
		if (str && _screen(screenIndex, &s))
			os_screen_put_font(&s, x, y, str);
	}

	void InitializeOSScreen()
	{
		cafeExportRegister("coreinit", OSScreenInit, LogType::Placeholder);
		cafeExportRegister("coreinit", OSScreenGetBufferSizeEx, LogType::Placeholder);
		cafeExportRegister("coreinit", OSScreenSetBufferEx, LogType::Placeholder);
		cafeExportRegister("coreinit", OSScreenEnableEx, LogType::Placeholder);
		cafeExportRegister("coreinit", OSScreenClearBufferEx, LogType::Placeholder);
		cafeExportRegister("coreinit", OSScreenFlipBuffersEx, LogType::Placeholder);
		cafeExportRegister("coreinit", OSScreenPutPixelEx, LogType::Placeholder);
		cafeExportRegister("coreinit", OSScreenPutFontEx, LogType::Placeholder);
	}
}
