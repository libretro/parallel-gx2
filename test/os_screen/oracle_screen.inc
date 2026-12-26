// coreinit_OSScreen.cpp's drawing as it was
	struct
	{
		sint32 x;
		sint32 y;
		sint32 pitch;
	}screenSizes[2] =
	{
		{ 1280, 720, 1280}, // TV
		{ 896, 480, 896 } // DRC (values might be incorrect)
	};

	void* currentScreenBasePtr[2] = { 0 };

	void _OSScreen_Clear(uint32 screenIndex, uint32 color)
	{
		if (!currentScreenBasePtr[screenIndex])
			return;

		uint32* output = (uint32*)currentScreenBasePtr[screenIndex];
		sint32 sizeInPixels = screenSizes[screenIndex].pitch * screenSizes[screenIndex].y;
		color = _swapEndianU32(color);
		for (sint32 i = 0; i < sizeInPixels; i++)
		{
			*output = color;
			output++;
		}
	}

	void OSScreenPutPixelEx(uint32 screenIndex, sint32 x, sint32 y, uint32 color)
	{
		if (screenIndex >= 2)
			return;
		if (x >= 0 && x < screenSizes[screenIndex].x && y >= 0 && y < screenSizes[screenIndex].y)
		{
			*(uint32*)((uint8*)currentScreenBasePtr[screenIndex] + (x + y * screenSizes[screenIndex].pitch) * 4) = _swapEndianS32(color);
		}
	}

	const char* osScreenCharset = "!\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~";

	sint32 _getOSScreenFontCharIndex(char c)
	{
		const char* charset = osScreenCharset;
		while (*charset)
		{
			if (*charset == c)
			{
				return (sint32)(charset - osScreenCharset);
			}
			charset++;
		}
		return -1;
	}

	void OSScreenPutFontEx(uint32 screenIndex, sint32 x, sint32 y, const char* str)
	{
		// characters are:
		// 16 x 32 (including the margin)
		// with a margin of 4 x 8

		if (y < 0)
		{
			debug_printf("OSScreenPutFontEx: y has invalid value\n");
			return;
		}

		sint32 px = x * 16;
		sint32 py = y * 24;
		sint32 initialPx = px;

		while (*str)
		{
			sint32 charIndex = _getOSScreenFontCharIndex(*str);
			if (*str == (uint8)'\n')
			{
				px = initialPx;
				py += 24;
				str++;
				continue;
			}
			if (charIndex >= 0)
			{
				const uint8* charBitmap = osscreenBitmapFont + charIndex * 50;
				for (sint32 fy = 0; fy < 25; fy++)
				{
					for (sint32 fx = 0; fx < 14; fx++)
					{
						if (((charBitmap[(fx / 8) + (fy) * 2] >> (7 - (fx & 7))) & 1) == 0)
							continue;
						*(uint32*)((uint8*)currentScreenBasePtr[screenIndex] + ((px + fx) + (py + fy) * screenSizes[screenIndex].pitch) * 4) = 0xFFFFFFFF;
					}
				}
			}
			px += 16;
			str++;
		}
	}
