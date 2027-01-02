// The host format a Latte surface format is held in and its decoder
// (latte_format.c, LatteFormatDecoder.h):
//  - the choice for every capability alone, none and all is the one in
//    golden.txt, which Vulkan's own code made before it moved to C;
//  - a depth format without a host format gets the placeholder;
//  - the surface format values are LatteReg.h's;
//  - every decoder is there, and writes the texels its host format holds;
//  - a component select adjusted as Vulkan's view did it (selects.txt), the
//    rest left, and a sampler's four packed for the shader as each alone.
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Renderer/LatteFormatDecoder.h"
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <stdio.h>
#include <string.h>

static_assert(LATTE_FMT_A1_B5_G5_R5_UNORM == (uint32)Latte::E_GX2SURFFMT::A1_B5_G5_R5_UNORM);
static_assert(LATTE_FMT_BC1_SRGB == (uint32)Latte::E_GX2SURFFMT::BC1_SRGB);
static_assert(LATTE_FMT_BC1_UNORM == (uint32)Latte::E_GX2SURFFMT::BC1_UNORM);
static_assert(LATTE_FMT_BC2_SRGB == (uint32)Latte::E_GX2SURFFMT::BC2_SRGB);
static_assert(LATTE_FMT_BC2_UNORM == (uint32)Latte::E_GX2SURFFMT::BC2_UNORM);
static_assert(LATTE_FMT_BC3_SRGB == (uint32)Latte::E_GX2SURFFMT::BC3_SRGB);
static_assert(LATTE_FMT_BC3_UNORM == (uint32)Latte::E_GX2SURFFMT::BC3_UNORM);
static_assert(LATTE_FMT_BC4_SNORM == (uint32)Latte::E_GX2SURFFMT::BC4_SNORM);
static_assert(LATTE_FMT_BC4_UNORM == (uint32)Latte::E_GX2SURFFMT::BC4_UNORM);
static_assert(LATTE_FMT_BC5_SNORM == (uint32)Latte::E_GX2SURFFMT::BC5_SNORM);
static_assert(LATTE_FMT_BC5_UNORM == (uint32)Latte::E_GX2SURFFMT::BC5_UNORM);
static_assert(LATTE_FMT_D16_UNORM == (uint32)Latte::E_GX2SURFFMT::D16_UNORM);
static_assert(LATTE_FMT_D24_S8_FLOAT == (uint32)Latte::E_GX2SURFFMT::D24_S8_FLOAT);
static_assert(LATTE_FMT_D24_S8_UNORM == (uint32)Latte::E_GX2SURFFMT::D24_S8_UNORM);
static_assert(LATTE_FMT_D32_FLOAT == (uint32)Latte::E_GX2SURFFMT::D32_FLOAT);
static_assert(LATTE_FMT_D32_S8_FLOAT == (uint32)Latte::E_GX2SURFFMT::D32_S8_FLOAT);
static_assert(LATTE_FMT_R10_G10_B10_A2_SNORM == (uint32)Latte::E_GX2SURFFMT::R10_G10_B10_A2_SNORM);
static_assert(LATTE_FMT_R10_G10_B10_A2_SRGB == (uint32)Latte::E_GX2SURFFMT::R10_G10_B10_A2_SRGB);
static_assert(LATTE_FMT_R10_G10_B10_A2_UNORM == (uint32)Latte::E_GX2SURFFMT::R10_G10_B10_A2_UNORM);
static_assert(LATTE_FMT_R11_G11_B10_FLOAT == (uint32)Latte::E_GX2SURFFMT::R11_G11_B10_FLOAT);
static_assert(LATTE_FMT_R16_FLOAT == (uint32)Latte::E_GX2SURFFMT::R16_FLOAT);
static_assert(LATTE_FMT_R16_G16_B16_A16_FLOAT == (uint32)Latte::E_GX2SURFFMT::R16_G16_B16_A16_FLOAT);
static_assert(LATTE_FMT_R16_G16_B16_A16_SNORM == (uint32)Latte::E_GX2SURFFMT::R16_G16_B16_A16_SNORM);
static_assert(LATTE_FMT_R16_G16_B16_A16_UINT == (uint32)Latte::E_GX2SURFFMT::R16_G16_B16_A16_UINT);
static_assert(LATTE_FMT_R16_G16_B16_A16_UNORM == (uint32)Latte::E_GX2SURFFMT::R16_G16_B16_A16_UNORM);
static_assert(LATTE_FMT_R16_G16_FLOAT == (uint32)Latte::E_GX2SURFFMT::R16_G16_FLOAT);
static_assert(LATTE_FMT_R16_G16_UNORM == (uint32)Latte::E_GX2SURFFMT::R16_G16_UNORM);
static_assert(LATTE_FMT_R16_SNORM == (uint32)Latte::E_GX2SURFFMT::R16_SNORM);
static_assert(LATTE_FMT_R16_UINT == (uint32)Latte::E_GX2SURFFMT::R16_UINT);
static_assert(LATTE_FMT_R16_UNORM == (uint32)Latte::E_GX2SURFFMT::R16_UNORM);
static_assert(LATTE_FMT_R24_X8_UNORM == (uint32)Latte::E_GX2SURFFMT::R24_X8_UNORM);
static_assert(LATTE_FMT_R32_FLOAT == (uint32)Latte::E_GX2SURFFMT::R32_FLOAT);
static_assert(LATTE_FMT_R32_G32_B32_A32_FLOAT == (uint32)Latte::E_GX2SURFFMT::R32_G32_B32_A32_FLOAT);
static_assert(LATTE_FMT_R32_G32_B32_A32_UINT == (uint32)Latte::E_GX2SURFFMT::R32_G32_B32_A32_UINT);
static_assert(LATTE_FMT_R32_G32_FLOAT == (uint32)Latte::E_GX2SURFFMT::R32_G32_FLOAT);
static_assert(LATTE_FMT_R32_G32_UINT == (uint32)Latte::E_GX2SURFFMT::R32_G32_UINT);
static_assert(LATTE_FMT_R32_UINT == (uint32)Latte::E_GX2SURFFMT::R32_UINT);
static_assert(LATTE_FMT_R32_X8_FLOAT == (uint32)Latte::E_GX2SURFFMT::R32_X8_FLOAT);
static_assert(LATTE_FMT_R4_G4_B4_A4_UNORM == (uint32)Latte::E_GX2SURFFMT::R4_G4_B4_A4_UNORM);
static_assert(LATTE_FMT_R4_G4_UNORM == (uint32)Latte::E_GX2SURFFMT::R4_G4_UNORM);
static_assert(LATTE_FMT_R5_G5_B5_A1_UNORM == (uint32)Latte::E_GX2SURFFMT::R5_G5_B5_A1_UNORM);
static_assert(LATTE_FMT_R5_G6_B5_UNORM == (uint32)Latte::E_GX2SURFFMT::R5_G6_B5_UNORM);
static_assert(LATTE_FMT_R8_G8_B8_A8_SINT == (uint32)Latte::E_GX2SURFFMT::R8_G8_B8_A8_SINT);
static_assert(LATTE_FMT_R8_G8_B8_A8_SNORM == (uint32)Latte::E_GX2SURFFMT::R8_G8_B8_A8_SNORM);
static_assert(LATTE_FMT_R8_G8_B8_A8_SRGB == (uint32)Latte::E_GX2SURFFMT::R8_G8_B8_A8_SRGB);
static_assert(LATTE_FMT_R8_G8_B8_A8_UINT == (uint32)Latte::E_GX2SURFFMT::R8_G8_B8_A8_UINT);
static_assert(LATTE_FMT_R8_G8_B8_A8_UNORM == (uint32)Latte::E_GX2SURFFMT::R8_G8_B8_A8_UNORM);
static_assert(LATTE_FMT_R8_G8_SNORM == (uint32)Latte::E_GX2SURFFMT::R8_G8_SNORM);
static_assert(LATTE_FMT_R8_G8_UNORM == (uint32)Latte::E_GX2SURFFMT::R8_G8_UNORM);
static_assert(LATTE_FMT_R8_SNORM == (uint32)Latte::E_GX2SURFFMT::R8_SNORM);
static_assert(LATTE_FMT_R8_UINT == (uint32)Latte::E_GX2SURFFMT::R8_UINT);
static_assert(LATTE_FMT_R8_UNORM == (uint32)Latte::E_GX2SURFFMT::R8_UNORM);
static_assert(LATTE_FMT_X24_G8_UINT == (uint32)Latte::E_GX2SURFFMT::X24_G8_UINT);
static_assert(LATTE_FMT_BIT_SRGB == (uint32)Latte::E_GX2SURFFMT::FMT_BIT_SRGB);
static_assert(LATTE_FMT_A2_B10_G10_R10_UNORM == (uint32)Latte::E_GX2SURFFMT::A2_B10_G10_R10_UNORM);

static const char *s_names[] = { "NONE", "A1_B5_G5_R5_UNORM_VULKAN", "A1_B5_G5_R5_UNORM_VULKAN_TO_RGBA8", "BC1", "BC1_RGB5A1", "BC1_RGBA8", "BC2", "BC2_RGBA8", "BC3", "BC3_RGBA8", "BC4", "BC4_R8", "BC5", "BC5_RG8", "D24_S8", "D32_S8_UINT_X24", "NULLDATA64", "R10_G10_B10_A2_SNORM_TO_RGBA16", "R10_G10_B10_A2_UNORM", "R11_G11_B10_FLOAT", "R16_FLOAT", "R16_G16", "R16_G16_B16_A16", "R16_G16_B16_A16_FLOAT", "R16_G16_B16_A16_UINT", "R16_G16_FLOAT", "R16_SNORM", "R16_UINT", "R16_UNORM", "R24_X8", "R32_FLOAT", "R32_G32_B32_A32_FLOAT", "R32_G32_B32_A32_UINT", "R32_G32_FLOAT", "R32_G32_UINT", "R32_UINT", "R4G4B4A4_UNORM_TO_RGBA8", "R4G4_UNORM_TO_RGBA8", "R4_G4", "R4_G4_B4_A4_UNORM", "R4_G4_UNORM_TO_ABGR4", "R5G6B5_UNORM_TO_RGBA8", "R5_G5_B5_A1_UNORM_SWAPPEDRB", "R5_G5_B5_A1_UNORM_SWAPPEDRB_TO_RGBA8", "R5_G6_B5_SWAPPEDRB", "R8", "R8_G8", "R8_G8_B8_A8", "R8_UINT", "X24_G8_UINT" };
static_assert(sizeof(s_names) / sizeof(s_names[0]) == LATTE_DEC_COUNT);

// The decoders' decode paths, which this test does not take
uint8* LatteTextureLoader_GetInput(LatteTextureLoaderCtx*, sint32, sint32) { return nullptr; }
extern "C" void texld_copy(texld_t*, uint8_t*, uint32_t, int, int) {}
extern "C" void texld_convert_5551(texld_t*, uint8_t*, int) {}
extern "C" uint8_t* texld_get_input(texld_t*, int32_t, int32_t) { return nullptr; }
extern "C" uint32_t addrlib_addr_linear(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return 0; }
extern "C" uint32_t addrlib_addr_macro_cached_tm04(uint32_t, uint32_t, const addrlib_cached_t*) { return 0; }

static int s_failures;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_failures++; } } while (0)

// Bytes a texel (a block, for the BC formats) of the host format holds
static int vk_texel_bytes(uint32 f)
{
	switch (f)
	{
	case VK_FORMAT_R4G4_UNORM_PACK8: case VK_FORMAT_R8_UNORM: case VK_FORMAT_R8_SNORM: case VK_FORMAT_R8_UINT:
		return 1;
	case VK_FORMAT_R4G4B4A4_UNORM_PACK16: case VK_FORMAT_R5G6B5_UNORM_PACK16: case VK_FORMAT_A1R5G5B5_UNORM_PACK16:
	case VK_FORMAT_R5G5B5A1_UNORM_PACK16: case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R8G8_SNORM: case VK_FORMAT_R16_UNORM:
	case VK_FORMAT_R16_SNORM: case VK_FORMAT_R16_UINT: case VK_FORMAT_R16_SFLOAT: case VK_FORMAT_D16_UNORM:
		return 2;
	case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SNORM: case VK_FORMAT_R8G8B8A8_UINT: case VK_FORMAT_R8G8B8A8_SINT:
	case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_R16G16_UNORM:
	case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R32_UINT: case VK_FORMAT_R32_SFLOAT: case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
	case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D24_UNORM_S8_UINT:
		return 4;
	case VK_FORMAT_R16G16B16A16_UNORM: case VK_FORMAT_R16G16B16A16_SNORM: case VK_FORMAT_R16G16B16A16_UINT:
	case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R32G32_UINT: case VK_FORMAT_R32G32_SFLOAT:
	case VK_FORMAT_D32_SFLOAT_S8_UINT: case VK_FORMAT_BC1_RGBA_UNORM_BLOCK: case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:
	case VK_FORMAT_BC4_UNORM_BLOCK: case VK_FORMAT_BC4_SNORM_BLOCK:
		return 8;
	case VK_FORMAT_R32G32B32A32_UINT: case VK_FORMAT_R32G32B32A32_SFLOAT: case VK_FORMAT_BC2_UNORM_BLOCK:
	case VK_FORMAT_BC2_SRGB_BLOCK: case VK_FORMAT_BC3_UNORM_BLOCK: case VK_FORMAT_BC3_SRGB_BLOCK:
	case VK_FORMAT_BC5_UNORM_BLOCK: case VK_FORMAT_BC5_SNORM_BLOCK:
		return 16;
	default:
		return 0;
	}
}

// selects.txt: every adjusted select; any other left as it is
static void test_selects(const char* path)
{
	static uint8 want[0x1000][8];
	unsigned f, s, a, rows = 0, packed = 0;
	char line[128];
	FILE* fp = fopen(path, "r");
	CHECK(fp != nullptr);
	if (!fp)
		return;
	for (f = 0; f < 0x1000; f++)
		for (s = 0; s < 8; s++)
			want[f][s] = (uint8)s;
	while (fgets(line, sizeof(line), fp))
	{
		if (line[0] == '#')
			continue;
		if (sscanf(line, "%x %u %u", &f, &s, &a) != 3 || f >= 0x1000 || s >= 8)
		{
			CHECK(!"a row of selects.txt");
			continue;
		}
		want[f][s] = (uint8)a;
		rows++;
	}
	fclose(fp);
	CHECK(rows >= 27);
	for (f = 0; f < 0x1000; f++)
		for (s = 0; s < 8; s++)
			if (latte_format_comp_sel(f, s) != want[f][s])
			{
				printf("FAIL: format %x select %u adjusted to %u, was %u\n", f, s, latte_format_comp_sel(f, s), want[f][s]);
				s_failures++;
			}
	// the four of a sampler's word4, each where the shader reads it
	for (f = 0; f < 0x1000; f += 5)
		for (s = 0; s < 0x1000; s += 3)
		{
			const uint32 word4 = (s << 16) | 0xF000FFFFu;
			const uint32 r = latte_format_swizzle(f, word4);
			packed++;
			for (unsigned c = 0; c < 4; c++)
				if (((r >> (3 * c)) & 7) != want[f][(s >> (3 * c)) & 7])
				{
					printf("FAIL: format %x swizzle %03x channel %u\n", f, s, c);
					s_failures++;
				}
			CHECK((r >> 12) == 0);
		}
	printf("latte_format: %u selects adjusted as Vulkan's view did, %u swizzles packed\n", rows, packed);
}

int main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : "golden.txt";
	test_selects(argc > 2 ? argv[2] : "selects.txt");
	FILE *fp = fopen(path, "r");
	char line[256];
	unsigned rows = 0, sized = 0, i, j;
	bool seen[0x1000] = {};
	LatteTextureLoaderCtx ctx{};
	CHECK(fp != nullptr);
	if (!fp)
		return 1;
	// every decoder, each once
	CHECK(LatteFormat_Decoder(LATTE_DEC_NONE) == nullptr);
	for (i = 1; i < LATTE_DEC_COUNT; i++)
	{
		CHECK(LatteFormat_Decoder((uint8)i) != nullptr);
		for (j = 1; j < i; j++)
			CHECK(LatteFormat_Decoder((uint8)i) != LatteFormat_Decoder((uint8)j));
	}
	while (fgets(line, sizeof(line), fp))
	{
		unsigned caps, depth, fmt, vk, aspect;
		int alt;
		char dec[64];
		latte_format_choice c;
		if (line[0] == '#')
			continue;
		if (sscanf(line, "%x %u %x %u %u %63s %d", &caps, &depth, &fmt, &vk, &aspect, dec, &alt) != 7)
		{
			CHECK(!"a row of golden.txt");
			continue;
		}
		rows++;
		latte_format_choose(fmt, (int)depth, caps, &c);
		if (c.vk_format != vk || c.vk_aspect != aspect || strcmp(s_names[c.decoder], dec) || c.alternate != alt || c.unsupported)
		{
			printf("FAIL: caps %x %s %x: %u %u %s %d, was %u %u %s %d\n", caps, depth ? "depth" : "colour", fmt,
				c.vk_format, c.vk_aspect, s_names[c.decoder], c.alternate, vk, aspect, dec, alt);
			s_failures++;
		}
		if (depth && caps == 0)
			seen[fmt] = true;
		// what the decoder writes is what the host format holds
		if (c.decoder != LATTE_DEC_NONE && c.decoder != LATTE_DEC_NULLDATA64 && vk_texel_bytes(c.vk_format))
		{
			sint32 b = LatteFormat_Decoder(c.decoder)->getBytesPerTexel(&ctx);
			sized++;
			if (b != vk_texel_bytes(c.vk_format))
			{
				printf("FAIL: %s writes %d bytes a texel, its host format %u holds %d\n", dec, b, c.vk_format, vk_texel_bytes(c.vk_format));
				s_failures++;
			}
		}
		else if (c.decoder != LATTE_DEC_NULLDATA64)
		{
			printf("FAIL: host format %u of %x has no size here\n", c.vk_format, fmt);
			s_failures++;
		}
	}
	fclose(fp);
	CHECK(rows > 700);
	// a depth format with no host format: the placeholder, flagged
	for (i = 0; i < 0x1000; i++)
		if (!seen[i])
		{
			latte_format_choice c;
			latte_format_choose(i, 1, 0, &c);
			if (!(c.unsupported && c.vk_format == VK_FORMAT_D16_UNORM && c.decoder == LATTE_DEC_NONE && c.alternate))
			{
				printf("FAIL: depth %x has no placeholder\n", i);
				s_failures++;
				break;
			}
		}
	printf("latte_format: %u choices as Vulkan made them, %u decoders sized as their host formats\n", rows, sized);
	if (s_failures)
		printf("latte_format_test: %d failure(s)\n", s_failures);
	else
		printf("latte_format_test: all passed\n");
	return s_failures != 0;
}
