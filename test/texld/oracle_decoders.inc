void decodeBC1Block(uint8* inputData, float* output4x4RGBA)
{
	// read colors
	uint16 c0 = *(uint16*)(inputData + 0);
	uint16 c1 = *(uint16*)(inputData + 2);
	// decode colors (RGB565 -> RGB888)
	float r[4];
	float g[4];
	float b[4];
	float a[4];
	b[0] = (float)((c0 >> 0) & 0x1F) / 31.0f;
	b[1] = (float)((c1 >> 0) & 0x1F) / 31.0f;
	g[0] = (float)((c0 >> 5) & 0x3F) / 63.0f;
	g[1] = (float)((c1 >> 5) & 0x3F) / 63.0f;
	r[0] = (float)((c0 >> 11) & 0x1F) / 31.0f;
	r[1] = (float)((c1 >> 11) & 0x1F) / 31.0f;
	a[0] = 1.0f;
	a[1] = 1.0f;
	a[2] = 1.0f;

	if (c0 > c1)
	{
		r[2] = (r[0] * 2.0f + r[1]) / 3.0f;
		r[3] = (r[0] * 1.0f + r[1] * 2.0f) / 3.0f;
		g[2] = (g[0] * 2.0f + g[1]) / 3.0f;
		g[3] = (g[0] * 1.0f + g[1] * 2.0f) / 3.0f;
		b[2] = (b[0] * 2.0f + b[1]) / 3.0f;
		b[3] = (b[0] * 1.0f + b[1] * 2.0f) / 3.0f;
		a[3] = 1.0f;
	}
	else
	{
		r[2] = (r[0] + r[1]) / 2.0f;
		r[3] = 0.0f;
		g[2] = (g[0] + g[1]) / 2.0f;
		g[3] = 0.0f;
		b[2] = (b[0] + b[1]) / 2.0f;
		b[3] = 0.0f;
		a[3] = 0.0f;
	}

	uint8* indexData = inputData + 4;
	float* colorOutputRGBA = output4x4RGBA;
	for (sint32 row = 0; row < 4; row++)
	{
		uint8 i0 = ((*indexData) >> 0) & 3;
		uint8 i1 = ((*indexData) >> 2) & 3;
		uint8 i2 = ((*indexData) >> 4) & 3;
		uint8 i3 = ((*indexData) >> 6) & 3;
		colorOutputRGBA[0] = r[i0];
		colorOutputRGBA[1] = g[i0];
		colorOutputRGBA[2] = b[i0];
		colorOutputRGBA[3] = a[i0];
		colorOutputRGBA += 4;
		colorOutputRGBA[0] = r[i1];
		colorOutputRGBA[1] = g[i1];
		colorOutputRGBA[2] = b[i1];
		colorOutputRGBA[3] = a[i1];
		colorOutputRGBA += 4;
		colorOutputRGBA[0] = r[i2];
		colorOutputRGBA[1] = g[i2];
		colorOutputRGBA[2] = b[i2];
		colorOutputRGBA[3] = a[i2];
		colorOutputRGBA += 4;
		colorOutputRGBA[0] = r[i3];
		colorOutputRGBA[1] = g[i3];
		colorOutputRGBA[2] = b[i3];
		colorOutputRGBA[3] = a[i3];
		colorOutputRGBA += 4;
		indexData++;
	}
}

void decodeBC2Block_UNORM(uint8* inputData, float* imageRGBA)
{
	uint32 color0 = *(uint16*)(inputData + 8);
	uint32 color1 = *(uint16*)(inputData + 10);
	uint32 colorIndices = *(uint32*)(inputData + 12);

	uint8 r0 = (color0 >> 11) & 0x1F;
	uint8 g0 = (color0 >> 5) & 0x3F;
	uint8 b0 = (color0 >> 0) & 0x1F;

	uint8 r1 = (color1 >> 11) & 0x1F;
	uint8 g1 = (color1 >> 5) & 0x3F;
	uint8 b1 = (color1 >> 0) & 0x1F;

	float r[4];
	float g[4];
	float b[4];
	r[0] = (float)r0 / 31.0f;
	r[1] = (float)r1 / 31.0f;
	r[2] = (r[0] * 2.0f + r[1]) / 3.0f;
	r[3] = (r[0] + r[1] * 2.0f) / 3.0f;
	g[0] = (float)g0 / 63.0f;
	g[1] = (float)g1 / 63.0f;
	g[2] = (g[0] * 2.0f + g[1]) / 3.0f;
	g[3] = (g[0] + g[1] * 2.0f) / 3.0f;
	b[0] = (float)b0 / 31.0f;
	b[1] = (float)b1 / 31.0f;
	b[2] = (b[0] * 2.0f + b[1]) / 3.0f;
	b[3] = (b[0] + b[1] * 2.0f) / 3.0f;

	for (sint32 py = 0; py < 4; py++)
	{
		for (sint32 px = 0; px < 4; px++)
		{
			uint8 colorIndex = (colorIndices >> (2 * (px + 4 * py))) & 0x03;
			sint32 pixelOffset = (px + py * 4) * 4;
			imageRGBA[pixelOffset + 0] = r[colorIndex];
			imageRGBA[pixelOffset + 1] = g[colorIndex];
			imageRGBA[pixelOffset + 2] = b[colorIndex];
		}
	}

	// decode alpha
	uint8* alphaData = (uint8*)(inputData + 0);
	for (sint32 py = 0; py < 4; py++)
	{
		for (sint32 px = 0; px < 4; px++)
		{
			uint32 alphaIndex = (px + py * 4);
			uint8 alphaCode = (alphaData[alphaIndex / 2] >> ((alphaIndex & 1) * 4)) & 0xF;
			alphaCode |= (alphaCode << 4);
			sint32 pixelOffset = (px + py * 4) * 4;
			imageRGBA[pixelOffset + 3] = (float)alphaCode / 255.0f; // alpha
		}
	}
}

void decodeBC3Block_UNORM(uint8* inputData, float* imageRGBA)
{
	uint32 color0 = *(uint16*)(inputData + 8);
	uint32 color1 = *(uint16*)(inputData + 10);
	uint32 colorIndices = *(uint32*)(inputData + 12);

	uint8 r0 = (color0 >> 11) & 0x1F;
	uint8 g0 = (color0 >> 5) & 0x3F;
	uint8 b0 = (color0 >> 0) & 0x1F;

	uint8 r1 = (color1 >> 11) & 0x1F;
	uint8 g1 = (color1 >> 5) & 0x3F;
	uint8 b1 = (color1 >> 0) & 0x1F;

	float r[4];
	float g[4];
	float b[4];
	r[0] = (float)r0 / 31.0f;
	r[1] = (float)r1 / 31.0f;
	r[2] = (r[0] * 2.0f + r[1]) / 3.0f;
	r[3] = (r[0] + r[1] * 2.0f) / 3.0f;
	g[0] = (float)g0 / 63.0f;
	g[1] = (float)g1 / 63.0f;
	g[2] = (g[0] * 2.0f + g[1]) / 3.0f;
	g[3] = (g[0] + g[1] * 2.0f) / 3.0f;
	b[0] = (float)b0 / 31.0f;
	b[1] = (float)b1 / 31.0f;
	b[2] = (b[0] * 2.0f + b[1]) / 3.0f;
	b[3] = (b[0] + b[1] * 2.0f) / 3.0f;

	for (sint32 py = 0; py < 4; py++)
	{
		for (sint32 px = 0; px < 4; px++)
		{
			uint8 colorIndex = (colorIndices >> (2 * (px + 4 * py))) & 0x03;
			sint32 pixelOffset = (px + py * 4) * 4;
			imageRGBA[pixelOffset + 0] = r[colorIndex];
			imageRGBA[pixelOffset + 1] = g[colorIndex];
			imageRGBA[pixelOffset + 2] = b[colorIndex];
			//imageRGBA[pixelOffset+3] = 1.0f; // alpha
		}
	}

	// decode alpha
	uint8 alpha0 = *(uint8*)(inputData + 0);
	uint8 alpha1 = *(uint8*)(inputData + 1);
	uint32 alphaCodeRow[2] = { 0 };
	alphaCodeRow[0] |= ((*(uint8*)(inputData + 2)) << 0);
	alphaCodeRow[0] |= ((*(uint8*)(inputData + 3)) << 8);
	alphaCodeRow[0] |= ((*(uint8*)(inputData + 4)) << 16);
	alphaCodeRow[1] |= ((*(uint8*)(inputData + 5)) << 0);
	alphaCodeRow[1] |= ((*(uint8*)(inputData + 6)) << 8);
	alphaCodeRow[1] |= ((*(uint8*)(inputData + 7)) << 16);

	float a[8];
	a[0] = (float)alpha0 / 255.0f;
	a[1] = (float)alpha1 / 255.0f;

	if (alpha0 > alpha1)
	{
		// 6 interpolated alpha values.
		a[2] = (a[0] * 6.0f + a[1] * 1.0f) / 7.0f;
		a[3] = (a[0] * 5.0f + a[1] * 2.0f) / 7.0f;
		a[4] = (a[0] * 4.0f + a[1] * 3.0f) / 7.0f;
		a[5] = (a[0] * 3.0f + a[1] * 4.0f) / 7.0f;
		a[6] = (a[0] * 2.0f + a[1] * 5.0f) / 7.0f;
		a[7] = (a[0] * 1.0f + a[1] * 6.0f) / 7.0f;
	}
	else
	{
		// 4 interpolated alpha values.
		a[2] = (a[0] * 4.0f + a[1] * 1.0f) / 5.0f;
		a[3] = (a[0] * 3.0f + a[1] * 2.0f) / 5.0f;
		a[4] = (a[0] * 2.0f + a[1] * 3.0f) / 5.0f;
		a[5] = (a[0] * 1.0f + a[1] * 4.0f) / 5.0f;
		a[6] = 0.0f;
		a[7] = 1.0f;
	}

	for (sint32 py = 0; py < 4; py++)
	{
		for (sint32 px = 0; px < 4; px++)
		{
			uint8 alphaCode = (alphaCodeRow[py / 2] >> 3 * (px + 4 * (py & 1))) & 0x07;
			sint32 pixelOffset = (px + py * 4) * 4;
			imageRGBA[pixelOffset + 3] = a[alphaCode]; // alpha
		}
	}
}

void decodeBC4Block_UNORM(uint8* blockStorage, float* rOutput)
{
	uint8* blockInput = (uint8*)blockStorage;
	float red[8];

	red[0] = ((float)(*(uint8*)(blockInput + 0))) / 255.0f;
	red[1] = ((float)(*(uint8*)(blockInput + 1))) / 255.0f;

	if (blockInput[0] > blockInput[1])
	{
		// 6 interpolated color values
		red[2] = (6 * red[0] + 1 * red[1]) / 7.0f; // bit code 010
		red[3] = (5 * red[0] + 2 * red[1]) / 7.0f; // bit code 011
		red[4] = (4 * red[0] + 3 * red[1]) / 7.0f; // bit code 100
		red[5] = (3 * red[0] + 4 * red[1]) / 7.0f; // bit code 101
		red[6] = (2 * red[0] + 5 * red[1]) / 7.0f; // bit code 110
		red[7] = (1 * red[0] + 6 * red[1]) / 7.0f; // bit code 111
	}
	else
	{
		// 4 interpolated color values
		red[2] = (4 * red[0] + 1 * red[1]) / 5.0f; // bit code 010
		red[3] = (3 * red[0] + 2 * red[1]) / 5.0f; // bit code 011
		red[4] = (2 * red[0] + 3 * red[1]) / 5.0f; // bit code 100
		red[5] = (1 * red[0] + 4 * red[1]) / 5.0f; // bit code 101
		red[6] = 0.0f;                       // bit code 110
		red[7] = 1.0f;                       // bit code 111
	}

	uint8* bitIndices = blockInput + 2;
	uint32 redRow0 = (((uint32)bitIndices[2]) << 16) | (((uint32)bitIndices[1]) << 8) | (((uint32)bitIndices[0]) << 0);
	uint32 redRow1 = (((uint32)bitIndices[5]) << 16) | (((uint32)bitIndices[4]) << 8) | (((uint32)bitIndices[3]) << 0);

	uint8 pRed[16];
	for (sint32 i = 0; i < 8; i++)
	{
		pRed[i] = (redRow0 >> (i * 3)) & 7;
		pRed[i + 8] = (redRow1 >> (i * 3)) & 7;
	}

	float* pixelOutput = rOutput;
	for (sint32 py = 0; py < 4; py++)
	{
		for (sint32 px = 0; px < 4; px++)
		{
			float c = red[pRed[px + py * 4]];
			*pixelOutput = c;
			pixelOutput++;
		}
	}
}

void decodeBC5Block_UNORM(uint8* blockStorage, float* rgOutput)
{
	uint8* blockInput = (uint8*)blockStorage;
	float red[8];
	float green[8];

	red[0] = ((float)(*(uint8*)(blockInput + 0))) / 255.0f;
	red[1] = ((float)(*(uint8*)(blockInput + 1))) / 255.0f;

	if (red[0] > red[1])
	{
		// 6 interpolated color values
		red[2] = (6 * red[0] + 1 * red[1]) / 7.0f; // bit code 010
		red[3] = (5 * red[0] + 2 * red[1]) / 7.0f; // bit code 011
		red[4] = (4 * red[0] + 3 * red[1]) / 7.0f; // bit code 100
		red[5] = (3 * red[0] + 4 * red[1]) / 7.0f; // bit code 101
		red[6] = (2 * red[0] + 5 * red[1]) / 7.0f; // bit code 110
		red[7] = (1 * red[0] + 6 * red[1]) / 7.0f; // bit code 111
	}
	else
	{
		// 4 interpolated color values
		red[2] = (4 * red[0] + 1 * red[1]) / 5.0f; // bit code 010
		red[3] = (3 * red[0] + 2 * red[1]) / 5.0f; // bit code 011
		red[4] = (2 * red[0] + 3 * red[1]) / 5.0f; // bit code 100
		red[5] = (1 * red[0] + 4 * red[1]) / 5.0f; // bit code 101
		red[6] = 0.0f;                       // bit code 110
		red[7] = 1.0f;                       // bit code 111
	}

	green[0] = ((float)(*(uint8*)(blockInput + 8))) / 255.0f;
	green[1] = ((float)(*(uint8*)(blockInput + 9))) / 255.0f;

	if (green[0] > green[1])
	{
		// 6 interpolated color values
		green[2] = (6 * green[0] + 1 * green[1]) / 7.0f; // bit code 010
		green[3] = (5 * green[0] + 2 * green[1]) / 7.0f; // bit code 011
		green[4] = (4 * green[0] + 3 * green[1]) / 7.0f; // bit code 100
		green[5] = (3 * green[0] + 4 * green[1]) / 7.0f; // bit code 101
		green[6] = (2 * green[0] + 5 * green[1]) / 7.0f; // bit code 110
		green[7] = (1 * green[0] + 6 * green[1]) / 7.0f; // bit code 111
	}
	else
	{
		// 4 interpolated color values
		green[2] = (4 * green[0] + 1 * green[1]) / 5.0f; // bit code 010
		green[3] = (3 * green[0] + 2 * green[1]) / 5.0f; // bit code 011
		green[4] = (2 * green[0] + 3 * green[1]) / 5.0f; // bit code 100
		green[5] = (1 * green[0] + 4 * green[1]) / 5.0f; // bit code 101
		green[6] = 0.0f;						   // bit code 110
		green[7] = 1.0f;                           // bit code 111
	}


	uint8* bitIndices = blockInput + 2;
	uint32 redRow0 = (((uint32)bitIndices[2]) << 16) | (((uint32)bitIndices[1]) << 8) | (((uint32)bitIndices[0]) << 0);
	uint32 redRow1 = (((uint32)bitIndices[5]) << 16) | (((uint32)bitIndices[4]) << 8) | (((uint32)bitIndices[3]) << 0);
	bitIndices = blockInput + 8 + 2;
	uint32 greenRow0 = (((uint32)bitIndices[2]) << 16) | (((uint32)bitIndices[1]) << 8) | (((uint32)bitIndices[0]) << 0);
	uint32 greenRow1 = (((uint32)bitIndices[5]) << 16) | (((uint32)bitIndices[4]) << 8) | (((uint32)bitIndices[3]) << 0);

	uint8 pRed[16];
	uint8 pGreen[16];
	for (sint32 i = 0; i < 8; i++)
	{
		pRed[i] = (redRow0 >> (i * 3)) & 7;
		pRed[i + 8] = (redRow1 >> (i * 3)) & 7;
		pGreen[i] = (greenRow0 >> (i * 3)) & 7;
		pGreen[i + 8] = (greenRow1 >> (i * 3)) & 7;
	}

	float* pixelOutput = rgOutput;
	for (sint32 py = 0; py < 4; py++)
	{
		for (sint32 px = 0; px < 4; px++)
		{
			float c = red[pRed[px + py * 4]];
			*pixelOutput = c;
			pixelOutput++;
			c = green[pGreen[px + py * 4]];
			*pixelOutput = c;
			pixelOutput++;
		}
	}
}

void decodeBC5Block_SNORM(uint8* blockStorage, float* rgOutput) // todo - can merge this with the UNORM implementation by using a template?
{
	uint8* blockInput = (uint8*)blockStorage;
	float red[8];
	float green[8];

	red[0] = ((float)(*(sint8*)(blockInput + 0)) + 128.0f) / 255.0f;
	red[1] = ((float)(*(sint8*)(blockInput + 1)) + 128.0f) / 255.0f;
	red[0] = (red[0] * 2.0f - 1.0f);
	red[1] = (red[1] * 2.0f - 1.0f);

	if (red[0] > red[1])
	{
		// 6 interpolated color values
		red[2] = (6 * red[0] + 1 * red[1]) / 7.0f; // bit code 010
		red[3] = (5 * red[0] + 2 * red[1]) / 7.0f; // bit code 011
		red[4] = (4 * red[0] + 3 * red[1]) / 7.0f; // bit code 100
		red[5] = (3 * red[0] + 4 * red[1]) / 7.0f; // bit code 101
		red[6] = (2 * red[0] + 5 * red[1]) / 7.0f; // bit code 110
		red[7] = (1 * red[0] + 6 * red[1]) / 7.0f; // bit code 111
	}
	else
	{
		// 4 interpolated color values
		red[2] = (4 * red[0] + 1 * red[1]) / 5.0f; // bit code 010
		red[3] = (3 * red[0] + 2 * red[1]) / 5.0f; // bit code 011
		red[4] = (2 * red[0] + 3 * red[1]) / 5.0f; // bit code 100
		red[5] = (1 * red[0] + 4 * red[1]) / 5.0f; // bit code 101
		red[6] = -1.0f;                       // bit code 110
		red[7] = 1.0f;                       // bit code 111
	}

	green[0] = ((float)(*(sint8*)(blockInput + 8)) + 128.0f) / 255.0f;
	green[1] = ((float)(*(sint8*)(blockInput + 9)) + 128.0f) / 255.0f;
	green[0] = (green[0] * 2.0f - 1.0f);
	green[1] = (green[1] * 2.0f - 1.0f);

	if (green[0] > green[1])
	{
		// 6 interpolated color values
		green[2] = (6 * green[0] + 1 * green[1]) / 7.0f; // bit code 010
		green[3] = (5 * green[0] + 2 * green[1]) / 7.0f; // bit code 011
		green[4] = (4 * green[0] + 3 * green[1]) / 7.0f; // bit code 100
		green[5] = (3 * green[0] + 4 * green[1]) / 7.0f; // bit code 101
		green[6] = (2 * green[0] + 5 * green[1]) / 7.0f; // bit code 110
		green[7] = (1 * green[0] + 6 * green[1]) / 7.0f; // bit code 111
	}
	else
	{
		// 4 interpolated color values
		green[2] = (4 * green[0] + 1 * green[1]) / 5.0f; // bit code 010
		green[3] = (3 * green[0] + 2 * green[1]) / 5.0f; // bit code 011
		green[4] = (2 * green[0] + 3 * green[1]) / 5.0f; // bit code 100
		green[5] = (1 * green[0] + 4 * green[1]) / 5.0f; // bit code 101
		green[6] = -1.0f;                       // bit code 110
		green[7] = 1.0f;                       // bit code 111
	}


	uint8* bitIndices = blockInput + 2;
	uint32 redRow0 = (((uint32)bitIndices[2]) << 16) | (((uint32)bitIndices[1]) << 8) | (((uint32)bitIndices[0]) << 0);
	uint32 redRow1 = (((uint32)bitIndices[5]) << 16) | (((uint32)bitIndices[4]) << 8) | (((uint32)bitIndices[3]) << 0);
	bitIndices = blockInput + 8 + 2;
	uint32 greenRow0 = (((uint32)bitIndices[2]) << 16) | (((uint32)bitIndices[1]) << 8) | (((uint32)bitIndices[0]) << 0);
	uint32 greenRow1 = (((uint32)bitIndices[5]) << 16) | (((uint32)bitIndices[4]) << 8) | (((uint32)bitIndices[3]) << 0);

	uint8 pRed[16];
	uint8 pGreen[16];
	for (sint32 i = 0; i < 8; i++)
	{
		pRed[i] = (redRow0 >> (i * 3)) & 7;
		pRed[i + 8] = (redRow1 >> (i * 3)) & 7;
		pGreen[i] = (greenRow0 >> (i * 3)) & 7;
		pGreen[i + 8] = (greenRow1 >> (i * 3)) & 7;
	}

	for (sint32 py = 0; py < 4; py++)
	{
		float* pixelOutput = rgOutput + (py * 4) * 2;
		for (sint32 px = 0; px < 4; px++)
		{
			float c = red[pRed[px + py * 4]];
			pixelOutput[0] = c;
			c = green[pGreen[px + py * 4]];
			pixelOutput[1] = c;
			pixelOutput += 2;
		}
	}
}


#define _BC_MIX(v0, v1, n0, n1, d, M) \
	((2u * ((uint32)(n0) * (uint32)(v0) + (uint32)(n1) * (uint32)(v1)) * 255u + (uint32)(d) * (uint32)(M)) \
	 / (2u * (uint32)(d) * (uint32)(M)))

// A pixel as the upload buffer wants it: R in the low byte, A in the high one.
static inline uint32 _bcPackRGBA(uint32 r, uint32 g, uint32 b, uint32 a)
{
	return r | (g << 8) | (b << 16) | (a << 24);
}

// The two RGB565 endpoints of a BC block as a four-entry palette. BC2 and BC3
// always mix in thirds; BC1 picks that or the halfway-plus-transparent form
// from the order of its endpoints, which is what fourColour says.
static inline void _bcColorPalette(uint32 c0, uint32 c1, bool fourColour, uint32* pal)
{
	const uint32 r0 = (c0 >> 11) & 0x1F, g0 = (c0 >> 5) & 0x3F, b0 = c0 & 0x1F;
	const uint32 r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
	pal[0] = _bcPackRGBA(_BC_MIX(r0, 0, 1, 0, 1, 31), _BC_MIX(g0, 0, 1, 0, 1, 63), _BC_MIX(b0, 0, 1, 0, 1, 31), 255);
	pal[1] = _bcPackRGBA(_BC_MIX(r1, 0, 1, 0, 1, 31), _BC_MIX(g1, 0, 1, 0, 1, 63), _BC_MIX(b1, 0, 1, 0, 1, 31), 255);
	if (fourColour)
	{
		pal[2] = _bcPackRGBA(_BC_MIX(r0, r1, 2, 1, 3, 31), _BC_MIX(g0, g1, 2, 1, 3, 63), _BC_MIX(b0, b1, 2, 1, 3, 31), 255);
		pal[3] = _bcPackRGBA(_BC_MIX(r0, r1, 1, 2, 3, 31), _BC_MIX(g0, g1, 1, 2, 3, 63), _BC_MIX(b0, b1, 1, 2, 3, 31), 255);
	}
	else
	{
		pal[2] = _bcPackRGBA(_BC_MIX(r0, r1, 1, 1, 2, 31), _BC_MIX(g0, g1, 1, 1, 2, 63), _BC_MIX(b0, b1, 1, 1, 2, 31), 255);
		pal[3] = 0; // black, and transparent
	}
}

// The eight-entry ramp BC3's alpha, BC4 and BC5 all share.
static inline void _bcValueRamp(uint32 v0, uint32 v1, uint32* ramp)
{
	ramp[0] = v0;
	ramp[1] = v1;
	if (v0 > v1)
	{
		for (uint32 i = 1; i < 7; i++)
			ramp[i + 1] = _BC_MIX(v0, v1, 7 - i, i, 7, 255);
	}
	else
	{
		for (uint32 i = 1; i < 5; i++)
			ramp[i + 1] = _BC_MIX(v0, v1, 5 - i, i, 5, 255);
		ramp[6] = 0;
		ramp[7] = 255;
	}
}

// The three-bit-per-pixel selector BC3 alpha, BC4 and BC5 all use, as one
// 48-bit run so a pixel's index is a shift rather than a row lookup.
static inline uint64 _bcRampIndices(const uint8* in)
{
	return (uint64)in[0] | ((uint64)in[1] << 8) | ((uint64)in[2] << 16) |
	       ((uint64)in[3] << 24) | ((uint64)in[4] << 32) | ((uint64)in[5] << 40);
}

static inline uint32 _bcRead16(const uint8* in)
{
	return (uint32)in[0] | ((uint32)in[1] << 8);
}

static inline uint32 _bcRead32(const uint8* in)
{
	return (uint32)in[0] | ((uint32)in[1] << 8) | ((uint32)in[2] << 16) | ((uint32)in[3] << 24);
}

inline void _bcDecodeBC1_rgba8(const uint8* in, uint32* out16)
{
	const uint32 c0 = _bcRead16(in + 0);
	const uint32 c1 = _bcRead16(in + 2);
	uint32 pal[4];
	_bcColorPalette(c0, c1, c0 > c1, pal);
	const uint32 bits = _bcRead32(in + 4);
	for (uint32 k = 0; k < 16; k++)
		out16[k] = pal[(bits >> (k * 2)) & 3];
}

inline void _bcDecodeBC2_rgba8(const uint8* in, uint32* out16)
{
	uint32 pal[4];
	_bcColorPalette(_bcRead16(in + 8), _bcRead16(in + 10), true, pal);
	const uint32 bits = _bcRead32(in + 12);
	for (uint32 k = 0; k < 16; k++)
	{
		// Four bits of alpha, repeated into both nibbles to reach 0..255.
		const uint32 a = (in[k >> 1] >> ((k & 1) * 4)) & 0xF;
		out16[k] = (pal[(bits >> (k * 2)) & 3] & 0x00FFFFFF) | ((a | (a << 4)) << 24);
	}
}

inline void _bcDecodeBC3_rgba8(const uint8* in, uint32* out16)
{
	uint32 pal[4];
	_bcColorPalette(_bcRead16(in + 8), _bcRead16(in + 10), true, pal);
	const uint32 bits = _bcRead32(in + 12);
	uint32 ramp[8];
	_bcValueRamp(in[0], in[1], ramp);
	const uint64 aIdx = _bcRampIndices(in + 2);
	for (uint32 k = 0; k < 16; k++)
		out16[k] = (pal[(bits >> (k * 2)) & 3] & 0x00FFFFFF) | (ramp[(aIdx >> (k * 3)) & 7] << 24);
}

inline void _bcDecodeBC4_r8(const uint8* in, uint8* out16)
{
	uint32 ramp[8];
	_bcValueRamp(in[0], in[1], ramp);
	const uint64 idx = _bcRampIndices(in + 2);
	for (uint32 k = 0; k < 16; k++)
		out16[k] = (uint8)ramp[(idx >> (k * 3)) & 7];
}

inline void _bcDecodeBC5_rg8(const uint8* in, uint8* out32)
{
	uint32 rRamp[8], gRamp[8];
	_bcValueRamp(in[0], in[1], rRamp);
	_bcValueRamp(in[8], in[9], gRamp);
	const uint64 rIdx = _bcRampIndices(in + 2);
	const uint64 gIdx = _bcRampIndices(in + 10);
	for (uint32 k = 0; k < 16; k++)
	{
		out32[k * 2 + 0] = (uint8)rRamp[(rIdx >> (k * 3)) & 7];
		out32[k * 2 + 1] = (uint8)gRamp[(gIdx >> (k * 3)) & 7];
	}
}


static inline uint16 _bcPack5551(uint32 rgba8)
{
	// Each channel rounds to nearest rather than truncating, which is what
	// keeps a flat colour from drifting darker every time it passes through.
	const uint32 r = (((rgba8 >>  0) & 0xFF) * 31 + 127) / 255;
	const uint32 g = (((rgba8 >>  8) & 0xFF) * 31 + 127) / 255;
	const uint32 b = (((rgba8 >> 16) & 0xFF) * 31 + 127) / 255;
	const uint32 a = ((rgba8 >> 24) & 0x80) ? 1u : 0u;
	// VK_FORMAT_R5G5B5A1_UNORM_PACK16: R 15..11, G 10..6, B 5..1, A 0.
	return (uint16)((r << 11) | (g << 6) | (b << 1) | a);
}


class TextureDecoder_R24_X8 : public TextureDecoder, public SingletonClass<TextureDecoder_R24_X8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 1 * sizeof(uint32);
				*(uint32*)(outputData + pixelOffset + 0) = 0;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_X24_G8_UINT : public TextureDecoder, public SingletonClass<TextureDecoder_X24_G8_UINT>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 1 * sizeof(uint32);
				*(uint32*)(outputData + pixelOffset + 0) = 0;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_NullData32 : public TextureDecoder, public SingletonClass<TextureDecoder_NullData32>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		memset(outputData, 0, sizeof(uint32) * getTexelCountX(textureLoader) * getTexelCountY(textureLoader));
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_NullData64 : public TextureDecoder, public SingletonClass<TextureDecoder_NullData64>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 8;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		memset(outputData, 0, sizeof(uint64) * getTexelCountX(textureLoader) * getTexelCountY(textureLoader));
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
	}
};

class TextureDecoder_R10_G10_B10_A2_SNORM_To_RGBA16 : public TextureDecoder, public SingletonClass<TextureDecoder_R10_G10_B10_A2_SNORM_To_RGBA16>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		// todo - implement
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			sint32 pixelOffset = (yc * textureLoader->width) * (2 * 4);
			sint16* pixelOutput = (sint16*)(outputData + pixelOffset);
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				uint32 v = (*(uint32*)(blockData + 0));
				*pixelOutput = 0;
				pixelOffset++;
				*pixelOutput = 0;
				pixelOffset++;
				*pixelOutput = 0;
				pixelOffset++;
				*pixelOutput = 0;
				pixelOffset++;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 r10 = ((*(uint32*)blockData) >> 0) & 0x3FF;
		uint16 g10 = ((*(uint32*)blockData) >> 10) & 0x3FF;
		uint16 b10 = ((*(uint32*)blockData) >> 20) & 0x3FF;
		uint8 a2 = ((*(uint32*)blockData) >> 30) & 0x3;
		*(outputPixel + 0) = (uint8)(r10 >> 6) / 2 + 128;
		*(outputPixel + 1) = (uint8)(g10 >> 6) / 2 + 128;
		*(outputPixel + 2) = (uint8)(b10 >> 6) / 2 + 128;
		*(outputPixel + 3) = a2 / 2 + 128;
	}
};

class TextureDecoder_A2_B10_G10_R10_UNORM_To_RGBA16 : public TextureDecoder, public SingletonClass<TextureDecoder_A2_B10_G10_R10_UNORM_To_RGBA16>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		// todo - implement
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			sint32 pixelOffset = (yc * textureLoader->width) * (2 * 4);
			sint16* pixelOutput = (sint16*)(outputData + pixelOffset);
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				uint32 v = (*(uint32*)(blockData + 0));
				*pixelOutput = 0;
				pixelOffset++;
				*pixelOutput = 0;
				pixelOffset++;
				*pixelOutput = 0;
				pixelOffset++;
				*pixelOutput = 0;
				pixelOffset++;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 a2 = ((*(uint32*)blockData) >> 0) & 0x3;
		uint16 r10 = ((*(uint32*)blockData) >> 2) & 0x3FF;
		uint16 g10 = ((*(uint32*)blockData) >> 12) & 0x3FF;
		uint16 b10 = ((*(uint32*)blockData) >> 22) & 0x3FF;
		*(outputPixel + 0) = (uint8)(r10 >> 6);
		*(outputPixel + 1) = (uint8)(g10 >> 6);
		*(outputPixel + 2) = (uint8)(b10 >> 6);
		*(outputPixel + 3) = a2;
	}
};

class TextureDecoder_R4_G4_UNORM_To_RGBA4 : public TextureDecoder, public SingletonClass<TextureDecoder_R4_G4_UNORM_To_RGBA4>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 2;
				uint8 v = (*(uint8*)(blockData + 0));
				*(uint8*)(outputData + pixelOffset + 0) = 0; // OpenGL has no RG4 format so we use RGBA4 instead and these two values (blue + alpha) are always set to zero
				*(uint8*)(outputData + pixelOffset + 1) = ((v >> 4) & 0xF) | ((v << 4) & 0xF0); // todo: Is this nibble swap correct?
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 c0 = (v0 & 0xF);
		uint8 c1 = (v0 >> 4) & 0xF;
		c0 = (c0 << 4) | c0;
		c1 = (c1 << 4) | c1;
		*(outputPixel + 0) = c0;
		*(outputPixel + 1) = c1;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4_G4_UNORM_To_ABGR4 : public TextureDecoder, public SingletonClass<TextureDecoder_R4_G4_UNORM_To_ABGR4>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 2;
				uint8 v = (*(uint8*)(blockData + 0));
				*(uint8*)(outputData + pixelOffset + 0) = 0;
				*(uint8*)(outputData + pixelOffset + 1) = v;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 c0 = (v0 & 0xF);
		uint8 c1 = (v0 >> 4) & 0xF;
		c0 = (c0 << 4) | c0;
		c1 = (c1 << 4) | c1;
		*(outputPixel + 0) = c0;
		*(outputPixel + 1) = c1;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4G4_UNORM_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R4G4_UNORM_To_RGBA8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 4;
				uint8 v0 = (*(uint8*)(blockData + 0));

				uint8 red4 = (v0 >> 4) & 0xF;
				uint8 green4 = (v0 & 0xF);

				red4 = (red4 << 4) | red4;
				green4 = (green4 << 4) | green4;

				*(uint8*)(outputData + pixelOffset + 0) = red4;
				*(uint8*)(outputData + pixelOffset + 1) = green4;
				*(uint8*)(outputData + pixelOffset + 2) = 0;
				*(uint8*)(outputData + pixelOffset + 3) = 255;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 red4 = (v0 >> 4) & 0xF;
		uint8 green4 = (v0 & 0xF);
		red4 = (red4 << 4) | red4;
		green4 = (green4 << 4) | green4;
		*(outputPixel + 0) = red4;
		*(outputPixel + 1) = green4;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4G4_UNORM_To_RG8 : public TextureDecoder, public SingletonClass<TextureDecoder_R4G4_UNORM_To_RG8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 2;
				uint8 v0 = (*(uint8*)(blockData + 0));

				uint8 red4 = (v0 >> 4) & 0xF;
				uint8 green4 = (v0 & 0xF);

				red4 = (red4 << 4) | red4;
				green4 = (green4 << 4) | green4;

				*(uint8*)(outputData + pixelOffset + 0) = red4;
				*(uint8*)(outputData + pixelOffset + 1) = green4;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 red4 = (v0 >> 4) & 0xF;
		uint8 green4 = (v0 & 0xF);
		red4 = (red4 << 4) | red4;
		green4 = (green4 << 4) | green4;
		*(outputPixel + 0) = red4;
		*(outputPixel + 1) = green4;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R4_G4_B4_A4_UNORM : public TextureDecoder, public SingletonClass<TextureDecoder_R4_G4_B4_A4_UNORM>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 2;
				uint8 v0 = (*(uint8*)(blockData + 0));
				uint8 v1 = (*(uint8*)(blockData + 1));
				*(uint8*)(outputData + pixelOffset + 0) = ((v1 >> 4) & 0xF) | ((v1 << 4) & 0xF0); // todo: Verify
				*(uint8*)(outputData + pixelOffset + 1) = ((v0 >> 4) & 0xF) | ((v0 << 4) & 0xF0); // todo: Verify
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 v1 = *(blockData + 1);
		uint8 c0 = (v0 & 0xF);
		uint8 c1 = (v0 >> 4) & 0xF;
		uint8 c2 = (v1 & 0xF);
		uint8 c3 = (v1 >> 4) & 0xF;
		c0 = (c0 << 4) | c0;
		c1 = (c1 << 4) | c1;
		c2 = (c2 << 4) | c2;
		c3 = (c3 << 4) | c3;
		*(outputPixel + 0) = c0;
		*(outputPixel + 1) = c1;
		*(outputPixel + 2) = c2;
		*(outputPixel + 3) = c3;
	}
};

class TextureDecoder_R4G4B4A4_UNORM_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R4G4B4A4_UNORM_To_RGBA8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 4;
				uint8 v0 = (*(uint8*)(blockData + 0));
				uint8 v1 = (*(uint8*)(blockData + 1));

				uint8 red4 = (v0 & 0xF);
				uint8 green4 = (v0 >> 4) & 0xF;
				uint8 blue4 = (v1) & 0xF;
				uint8 alpha4 = (v1 >> 4) & 0xF;

				red4 = (red4 << 4) | red4;
				green4 = (green4 << 4) | green4;
				blue4 = (blue4 << 4) | blue4;
				alpha4 = (alpha4 << 4) | alpha4;

				*(uint8*)(outputData + pixelOffset + 0) = red4;
				*(uint8*)(outputData + pixelOffset + 1) = green4;
				*(uint8*)(outputData + pixelOffset + 2) = blue4;
				*(uint8*)(outputData + pixelOffset + 3) = alpha4;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 v0 = *(blockData + 0);
		uint8 v1 = *(blockData + 1);

		uint8 red4 = (v0 & 0xF);
		uint8 green4 = (v0 >> 4) & 0xF;
		uint8 blue4 = (v1) & 0xF;
		uint8 alpha4 = (v1 >> 4) & 0xF;

		red4 = (red4 << 4) | red4;
		green4 = (green4 << 4) | green4;
		blue4 = (blue4 << 4) | blue4;
		alpha4 = (alpha4 << 4) | alpha4;

		*(outputPixel + 0) = red4;
		*(outputPixel + 1) = green4;
		*(outputPixel + 2) = blue4;
		*(outputPixel + 3) = alpha4;
	}
};

class TextureDecoder_R5_G6_B5_swappedRB : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G6_B5_swappedRB>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 2;
				uint16 colorData = (*(uint16*)(blockData + 0));

				// colorData >> 0 -> red
				// colorData >> 5 -> green
				// colorData >> 11 -> blue

				colorData = ((colorData >> 11) & 0x1F) | (colorData & (0x3F << 5)) | ((colorData << 11) & (0x1F << 11));

				//// swap order of components
				////uint8 red5 = (colorData>>0)&0x1F;
				////uint8 green5 = (colorData>>5)&0x1F;
				////uint8 blue5 = (colorData>>10)&0x1F;
				////uint8 alpha1 = (colorData>>15)&0x1;
				////colorData = blue5|(green5<<5)|(red5<<10)|(alpha1<<15);
				////*(uint16*)(outputData+pixelOffset+0) = colorData;
				//uint8 red5 = (colorData >> 11) & 0x1F;
				//uint8 green5 = (colorData >> 6) & 0x1F;
				//uint8 blue5 = (colorData >> 1) & 0x1F;
				//uint8 alpha1 = (colorData >> 0) & 0x1;
				////colorData = blue5|(green5<<5)|(red5<<10)|(alpha1<<15);
				////colorData = (blue5<<11)|(green5<<6)|(red5<<1)|(alpha1<<0);
				* (uint16*)(outputData + pixelOffset + 0) = colorData;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 0) & 0x1F;
		uint8 green6 = (colorData >> 5) & 0x3F;
		uint8 blue5 = (colorData >> 11) & 0x1F;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green6 << 2) | (green6 >> 4);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_R5G6B5_UNORM_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R5G6B5_UNORM_To_RGBA8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 4;
				uint16 v0 = (*(uint16*)(blockData + 0));

				uint8 c0 = (v0 & 0x1F);
				uint8 c1 = (v0 >> 5) & 0x3F;
				uint8 c2 = (v0 >> 11) & 0x1F;

				c0 = (c0 << 3) | c0 >> 3;// blue
				c1 = (c1 << 2) | c1 >> 4;// green
				c2 = (c2 << 3) | c2 >> 3;// red

				*(uint8*)(outputData + pixelOffset + 0) = c0;// blue
				*(uint8*)(outputData + pixelOffset + 1) = c1;// green
				*(uint8*)(outputData + pixelOffset + 2) = c2;// red
				*(uint8*)(outputData + pixelOffset + 3) = 255;//alpha
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 v0 = *(uint16*)(blockData + 0);
		uint8 c0 = (v0 & 0x1F);// red
		uint8 c1 = (v0 >> 5) & 0x3F;// green
		uint8 c2 = (v0 >> 11) & 0x1F; // blue
		c0 = (c0 << 3) | c0 >> 3;
		c1 = (c1 << 2) | c1 >> 4;
		c2 = (c2 << 3) | c2 >> 3;
		*(outputPixel + 0) = c0;// red
		*(outputPixel + 1) = c1;// green
		*(outputPixel + 2) = c2;// blue
		*(outputPixel + 3) = 255;// alpha
	}
};

class TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_R5_G5_B5_A1_UNORM_swappedRB_To_RGBA8>
{
public:
//2656
    sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
    {
        return 4;
    }

    void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
    {
        for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
        {
            sint32 yc = y;
            for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
            {
                uint16* blockData = (uint16*)LatteTextureLoader_GetInput(textureLoader, x, y);
                sint32 pixelOffset = (x + yc * textureLoader->width) * 4;
                uint32 colorData = (*(uint16*)(blockData + 0));
                // swap order of components
                uint8 red = (colorData >> 0) & 0x1F;
                uint8 green = (colorData >> 5) & 0x1F;
                uint8 blue = (colorData >> 10) & 0x1F;
                uint8 alpha = (colorData >> 15) & 0x1;

                red = red << 3 | red >> 2;
                green = green << 3 | green >> 2;
                blue = blue << 3 | blue >> 2;
                alpha = alpha * 0xff;

                // MSB...LSB : ABGR
                colorData = (alpha << 24) | (blue << 16) | (green << 8) | red;
                *(uint32*)(outputData + pixelOffset + 0) = colorData;
            }
        }
    }

    void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
    {
        uint16 colorData = (*(uint16*)blockData);
        uint8 red = (colorData >> 0) & 0x1F;
        uint8 green = (colorData >> 5) & 0x1F;
        uint8 blue = (colorData >> 10) & 0x1F;
        uint8 alpha = (colorData >> 15) & 0x1;
        *(outputPixel + 0) = (red << 3) | (red >> 2);
        *(outputPixel + 1) = (green << 3) | (green >> 2);
        *(outputPixel + 2) = (blue << 3) | (blue >> 2);
        *(outputPixel + 3) = alpha * 0xff;
    }

};

class TextureDecoder_A1_B5_G5_R5_UNORM_vulkan : public TextureDecoder, public SingletonClass<TextureDecoder_A1_B5_G5_R5_UNORM_vulkan>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 yc = y;
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 pixelOffset = (x + yc * textureLoader->width) * 2;
				uint16 colorData = (*(uint16*)(blockData + 0));
				// swap order of components
				uint8 red5 = (colorData >> 11) & 0x1F;
				uint8 green5 = (colorData >> 6) & 0x1F;
				uint8 blue5 = (colorData >> 1) & 0x1F;
				uint8 alpha1 = (colorData >> 0) & 0x1;
				colorData = blue5 | (green5 << 5) | (red5 << 10) | (alpha1 << 15);
				*(uint16*)(outputData + pixelOffset + 0) = colorData;
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint16 colorData = (*(uint16*)blockData);
		uint8 red5 = (colorData >> 11) & 0x1F;
		uint8 green5 = (colorData >> 6) & 0x1F;
		uint8 blue5 = (colorData >> 1) & 0x1F;
		uint8 alpha1 = (colorData >> 0) & 0x1;
		*(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
		*(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
		*(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
		*(outputPixel + 3) = (alpha1 << 3);
	}
};

class TextureDecoder_A1_B5_G5_R5_UNORM_vulkan_To_RGBA8 : public TextureDecoder, public SingletonClass<TextureDecoder_A1_B5_G5_R5_UNORM_vulkan_To_RGBA8>
{
public:
    sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
    {
        return 4;
    }

    void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
    {
        for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
        {
            sint32 yc = y;
            for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
            {
                uint16* blockData = (uint16*)LatteTextureLoader_GetInput(textureLoader, x, y);
                sint32 pixelOffset = (x + yc * textureLoader->width) * 4;
                uint32 colorData = (*(uint16*)(blockData + 0));
                // swap order of components
                uint8 red = (colorData >> 11) & 0x1F;
                uint8 green = (colorData >> 6) & 0x1F;
                uint8 blue = (colorData >> 1) & 0x1F;
                uint8 alpha = (colorData >> 0) & 0x1;

                red = red << 3 | red >> 2;
                green = green << 3 | green >> 2;
                blue = blue << 3 | blue >> 2;
                alpha = alpha * 0xff;

                // MSB...LSB ABGR
                colorData = red | (green << 8) | (blue << 16) | (alpha << 24);
                *(uint32*)(outputData + pixelOffset + 0) = colorData;
            }
        }
    }

    void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
    {
        uint16 colorData = (*(uint16*)blockData);
        uint8 red5 = (colorData >> 11) & 0x1F;
        uint8 green5 = (colorData >> 6) & 0x1F;
        uint8 blue5 = (colorData >> 1) & 0x1F;
        uint8 alpha1 = (colorData >> 0) & 0x1;
        *(outputPixel + 0) = (red5 << 3) | (red5 >> 2);
        *(outputPixel + 1) = (green5 << 3) | (green5 >> 2);
        *(outputPixel + 2) = (blue5 << 3) | (blue5 >> 2);
        *(outputPixel + 3) = (alpha1 << 3);
    }
};

class TextureDecoder_BC1_UNORM_uncompress_generic : public TextureDecoder
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				// decode 4x4 pixels at once
				float rgbaBlock[4 * 4 * 4];
				decodeBC1Block(blockData, rgbaBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
				{
					sint32 yc = y + py;
					for (sint32 px = 0; px < blockSizeX; px++)
					{
						sint32 pixelOffset = (x + px + yc * textureLoader->width) * 16; // write to target buffer
						float red = rgbaBlock[(px + py * 4) * 4 + 0];
						float green = rgbaBlock[(px + py * 4) * 4 + 1];
						float blue = rgbaBlock[(px + py * 4) * 4 + 2];
						float alpha = rgbaBlock[(px + py * 4) * 4 + 3];
						*(float*)(outputData + pixelOffset + 0) = red;
						*(float*)(outputData + pixelOffset + 4) = green;
						*(float*)(outputData + pixelOffset + 8) = blue;
						*(float*)(outputData + pixelOffset + 12) = alpha;
					}
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		BC1_GetPixel(blockData, blockOffsetX, blockOffsetY, outputPixel);
	}
};

class TextureDecoder_BC2_UNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC2_UNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				// decode 4x4 pixels at once
				float rgbaBlock[4 * 4 * 4];
				decodeBC2Block_UNORM(blockData, rgbaBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
				{
					sint32 yc = y + py;
					for (sint32 px = 0; px < blockSizeX; px++)
					{
						sint32 pixelOffset = (x + px + yc * textureLoader->width) * 16; // write to target buffer
						float red = rgbaBlock[(px + py * 4) * 4 + 0];
						float green = rgbaBlock[(px + py * 4) * 4 + 1];
						float blue = rgbaBlock[(px + py * 4) * 4 + 2];
						float alpha = rgbaBlock[(px + py * 4) * 4 + 3];
						*(float*)(outputData + pixelOffset + 0) = red;
						*(float*)(outputData + pixelOffset + 4) = green;
						*(float*)(outputData + pixelOffset + 8) = blue;
						*(float*)(outputData + pixelOffset + 12) = alpha;
					}
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgbaBlock[4 * 4 * 4];
		decodeBC2Block_UNORM(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC2_SRGB_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC2_SRGB_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		// todo - apply srgb conversion
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				// decode 4x4 pixels at once
				float rgbaBlock[4 * 4 * 4];
				decodeBC2Block_UNORM(blockData, rgbaBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
				{
					sint32 yc = y + py;
					for (sint32 px = 0; px < blockSizeX; px++)
					{
						sint32 pixelOffset = (x + px + yc * textureLoader->width) * 16; // write to target buffer
						float red = rgbaBlock[(px + py * 4) * 4 + 0];
						float green = rgbaBlock[(px + py * 4) * 4 + 1];
						float blue = rgbaBlock[(px + py * 4) * 4 + 2];
						float alpha = rgbaBlock[(px + py * 4) * 4 + 3];
						*(float*)(outputData + pixelOffset + 0) = red;
						*(float*)(outputData + pixelOffset + 4) = green;
						*(float*)(outputData + pixelOffset + 8) = blue;
						*(float*)(outputData + pixelOffset + 12) = alpha;
					}
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo - apply srgb conversion
		float rgbaBlock[4 * 4 * 4];
		decodeBC2Block_UNORM(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC3_uncompress_generic : public TextureDecoder
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				// decode 4x4 pixels at once
				float rgbaBlock[4 * 4 * 4];
				decodeBC3Block_UNORM(blockData, rgbaBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
				{
					sint32 yc = y + py;
					for (sint32 px = 0; px < blockSizeX; px++)
					{
						sint32 pixelOffset = (x + px + yc * textureLoader->width) * 16; // write to target buffer
						float red = rgbaBlock[(px + py * 4) * 4 + 0];
						float green = rgbaBlock[(px + py * 4) * 4 + 1];
						float blue = rgbaBlock[(px + py * 4) * 4 + 2];
						float alpha = rgbaBlock[(px + py * 4) * 4 + 3];
						*(float*)(outputData + pixelOffset + 0) = red;
						*(float*)(outputData + pixelOffset + 4) = green;
						*(float*)(outputData + pixelOffset + 8) = blue;
						*(float*)(outputData + pixelOffset + 12) = alpha;
					}
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgbaBlock[4 * 4 * 4];
		decodeBC3Block_UNORM(blockData, rgbaBlock);
		float red = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 0];
		float green = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 1];
		float blue = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 2];
		float alpha = rgbaBlock[(blockOffsetX + blockOffsetY * 4) * 4 + 3];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = (uint8)(blue * 255.0f);
		*(outputPixel + 3) = (uint8)(alpha * 255.0f);
	}
};

class TextureDecoder_BC4_UNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC4_UNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				// decode 4x4 pixels at once
				float rBlock[4 * 4 * 1];
				decodeBC4Block_UNORM(blockData, rBlock);

				for (sint32 py = 0; py < blockSizeY; py++)
				{
					sint32 yc = y + py;
					for (sint32 px = 0; px < blockSizeX; px++)
					{
						sint32 pixelOffset = (x + px + yc * textureLoader->width) * 8; // write to target buffer
						float red = rBlock[(px + py * 4) * 1 + 0];
						*(float*)(outputData + pixelOffset + 0) = red;
						*(float*)(outputData + pixelOffset + 4) = 0.0f;
					}
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rBlock[4 * 4 * 1];
		decodeBC4Block_UNORM(blockData, rBlock);
		float red = rBlock[(blockOffsetX + blockOffsetY * 4) * 1 + 0];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = 0;
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_BC5_UNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC5_UNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				// decode 4x4 pixels at once
				float rgBlock[4 * 4 * 2];
				decodeBC5Block_UNORM(blockData, rgBlock);

				for (sint32 py = 0; py < blockSizeY; py++)
				{
					sint32 yc = y + py;
					for (sint32 px = 0; px < blockSizeX; px++)
					{
						sint32 pixelOffset = (x + px + yc * textureLoader->width) * 8; // write to target buffer
						float red = rgBlock[(px + py * 4) * 2 + 0];
						float green = rgBlock[(px + py * 4) * 2 + 1];
						*(float*)(outputData + pixelOffset + 0) = red;
						*(float*)(outputData + pixelOffset + 4) = green;
					}
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		float rgBlock[4 * 4 * 2];
		decodeBC5Block_UNORM(blockData, rgBlock);
		float red = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 0];
		float green = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 1];
		*(outputPixel + 0) = (uint8)(red * 255.0f);
		*(outputPixel + 1) = (uint8)(green * 255.0f);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

class TextureDecoder_BC5_SNORM_uncompress : public TextureDecoder, public SingletonClass<TextureDecoder_BC5_SNORM_uncompress>
{
public:

	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2 * 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				// decode 4x4 pixels at once
				float rgBlock[4 * 4 * 2];
				decodeBC5Block_SNORM(blockData, rgBlock);

				for (sint32 py = 0; py < blockSizeY; py++)
				{
					sint32 yc = y + py;
					for (sint32 px = 0; px < blockSizeX; px++)
					{
						sint32 pixelOffset = (x + px + yc * textureLoader->width) * 8; // write to target buffer
						float red = rgBlock[(px + py * 4) * 2 + 0];
						float green = rgBlock[(px + py * 4) * 2 + 1];
						*(float*)(outputData + pixelOffset + 0) = red;
						*(float*)(outputData + pixelOffset + 4) = green;
					}
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		// todo: fix BC5 SNORM dumping
		float rgBlock[4 * 4 * 2];
		decodeBC5Block_SNORM(blockData, rgBlock);
		float red = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 0];
		float green = rgBlock[(blockOffsetX + blockOffsetY * 4) * 2 + 1];
		*(outputPixel + 0) = (uint8)((0.5f + red * 0.5f) * 255.0f);
		*(outputPixel + 1) = (uint8)((0.5f + green * 0.5f) * 255.0f);
		*(outputPixel + 2) = 0;
		*(outputPixel + 3) = 255;
	}
};

template<void (*TDecodeBlock)(const uint8*, uint32*)>
class TextureDecoder_BCn_rgba8 : public TextureDecoder
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 4;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				uint32 rgbaBlock[4 * 4];
				TDecodeBlock(blockData, rgbaBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
				{
					uint32* out = (uint32*)outputData + (x + (y + py) * textureLoader->width);
					// A whole row of a full block is four pixels side by side
					// in both layouts, so it moves in one go; only blocks
					// hanging off the right edge are copied pixel by pixel.
					if (blockSizeX == 4)
						memcpy(out, rgbaBlock + py * 4, 4 * sizeof(uint32));
					else
						memcpy(out, rgbaBlock + py * 4, blockSizeX * sizeof(uint32));
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint32 rgbaBlock[4 * 4];
		TDecodeBlock(blockData, rgbaBlock);
		memcpy(outputPixel, rgbaBlock + (blockOffsetX + blockOffsetY * 4), sizeof(uint32));
	}
};

class TextureDecoder_BC1_rgb5a1 : public TextureDecoder, public SingletonClass<TextureDecoder_BC1_rgb5a1>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				uint32 rgbaBlock[4 * 4];
				_bcDecodeBC1_rgba8(blockData, rgbaBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
				{
					uint16* out = (uint16*)outputData + (x + (y + py) * textureLoader->width);
					for (sint32 px = 0; px < blockSizeX; px++)
						out[px] = _bcPack5551(rgbaBlock[px + py * 4]);
				}
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint32 rgbaBlock[4 * 4];
		_bcDecodeBC1_rgba8(blockData, rgbaBlock);
		memcpy(outputPixel, rgbaBlock + (blockOffsetX + blockOffsetY * 4), sizeof(uint32));
	}
};

class TextureDecoder_BC4_r8 : public TextureDecoder, public SingletonClass<TextureDecoder_BC4_r8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 1;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				uint8 rBlock[4 * 4];
				_bcDecodeBC4_r8(blockData, rBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
					memcpy(outputData + x + (y + py) * textureLoader->width, rBlock + py * 4, blockSizeX);
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 rBlock[4 * 4];
		_bcDecodeBC4_r8(blockData, rBlock);
		outputPixel[0] = rBlock[blockOffsetX + blockOffsetY * 4];
		outputPixel[1] = 0;
		outputPixel[2] = 0;
		outputPixel[3] = 255;
	}
};

class TextureDecoder_BC5_rg8 : public TextureDecoder, public SingletonClass<TextureDecoder_BC5_rg8>
{
public:
	sint32 getBytesPerTexel(LatteTextureLoaderCtx* textureLoader) override
	{
		return 2;
	}

	void decode(LatteTextureLoaderCtx* textureLoader, uint8* outputData) override
	{
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				sint32 blockSizeX = (std::min)(4, textureLoader->width - x);
				sint32 blockSizeY = (std::min)(4, textureLoader->height - y);
				uint8 rgBlock[4 * 4 * 2];
				_bcDecodeBC5_rg8(blockData, rgBlock);
				for (sint32 py = 0; py < blockSizeY; py++)
					memcpy(outputData + (x + (y + py) * textureLoader->width) * 2, rgBlock + py * 4 * 2, blockSizeX * 2);
			}
		}
	}

	void decodePixelToRGBA(uint8* blockData, uint8* outputPixel, uint8 blockOffsetX, uint8 blockOffsetY) override
	{
		uint8 rgBlock[4 * 4 * 2];
		_bcDecodeBC5_rg8(blockData, rgBlock);
		const uint8* pixel = rgBlock + (blockOffsetX + blockOffsetY * 4) * 2;
		outputPixel[0] = pixel[0];
		outputPixel[1] = pixel[1];
		outputPixel[2] = 0;
		outputPixel[3] = 255;
	}
};

class TextureDecoder_BC1_rgba8 : public TextureDecoder_BCn_rgba8<_bcDecodeBC1_rgba8>, public SingletonClass<TextureDecoder_BC1_rgba8> {};
class TextureDecoder_BC2_rgba8 : public TextureDecoder_BCn_rgba8<_bcDecodeBC2_rgba8>, public SingletonClass<TextureDecoder_BC2_rgba8> {};
class TextureDecoder_BC3_rgba8 : public TextureDecoder_BCn_rgba8<_bcDecodeBC3_rgba8>, public SingletonClass<TextureDecoder_BC3_rgba8> {};
class TextureDecoder_BC1_UNORM_uncompress : public TextureDecoder_BC1_UNORM_uncompress_generic, public SingletonClass<TextureDecoder_BC1_UNORM_uncompress> {};
class TextureDecoder_BC3_UNORM_uncompress : public TextureDecoder_BC3_uncompress_generic, public SingletonClass<TextureDecoder_BC3_UNORM_uncompress> {};
