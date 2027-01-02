// latte_texld.c (the texture loader's texel addresses, its copies between a
// surface and a linear image, and the readback's writes) and latte_texdec.c
// (the decoders that convert texels) against the C++ they replace
// (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <chrono>

#include "Cafe/HW/Latte/Core/latte_texld.h"
#include "Cafe/HW/Latte/Core/latte_texdec.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x5EED2468;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

// guest memory twice: the C's and the C++'s
static const uint32_t MEM = 0x2000000;
static uint8_t* s_mem_c = (uint8_t*)calloc(MEM, 1);
static uint8_t* s_mem_o = (uint8_t*)calloc(MEM, 1);
static const uint32_t IMAGE = 0x100000;

static const uint32_t formats[] = { 0x001, 0x005, 0x007, 0x008, 0x00A, 0x019, 0x01A, 0x01F, 0x022, 0x00D, 0x00E, 0x010,
	0x031, 0x032, 0x033, 0x034, 0x035, 0x41A, 0x81A, 0x806, 0x80E, 0x81F, 0x816, 0x80D, 0x011, 0x01D, 0x023 };

static bool compressed_fmt(uint32_t f)
{
	uint32_t hw = f & 0x3F;
	return hw >= 0x31 && hw <= 0x35;
}

struct surface
{
	uint32_t format, dim, width, height, depth, levels, pitch, tileMode, swizzle, mipAddr, size;
};

// a random surface that fits the memory, its mip chain after its image
static bool make_surface(surface& s)
{
	s.format = formats[rnd() % (sizeof(formats) / sizeof(formats[0]))];
	static const uint32_t dims[] = { 1, 1, 1, 5, 2, 0 };
	s.dim = dims[rnd() % 6];
	switch (rnd() % 4)
	{
	case 0: s.width = 1 + rnd() % 64; s.height = 1 + rnd() % 64; break;
	case 1: s.width = 1u << (rnd() % 10); s.height = 1u << (rnd() % 10); break;
	case 2: s.width = 8 * (1 + rnd() % 64); s.height = 8 * (1 + rnd() % 32); break;
	default: s.width = 1 + rnd() % 700; s.height = 1 + rnd() % 300; break;
	}
	if (s.dim == 0)
		s.height = 1;
	s.depth = (s.dim == 5 || s.dim == 2) ? 1 + rnd() % 8 : 1;
	s.tileMode = (rnd() % 4 == 0) ? rnd() % 2 : rnd() % 16;
	s.swizzle = (rnd() & 7) << 8;
	uint32_t maxLevels = 1;
	while ((s.width >> maxLevels) || (s.height >> maxLevels))
		maxLevels++;
	s.levels = 1 + rnd() % maxLevels;
	addrlib_surface_t info;
	addrlib_surface_info(s.format, s.width, s.height, s.depth, s.dim, s.tileMode, 0, 0, &info, 0, 0);
	s.pitch = info.pitch;
	s.size = (uint32_t)info.surfSize;
	if (s.size == 0 || IMAGE + 4ull * s.size + 0x10000 > MEM)
		return false;
	s.mipAddr = (IMAGE + s.size + 0x1FFF) & ~0xFFFu;
	return true;
}

static void begin(texld_t* ld, const surface& s, uint32_t slice, uint32_t mip)
{
	memset(ld, 0, sizeof(*ld));
	oracle_setup(s_mem_o);
	oracle_begin(ld, slice, mip, IMAGE, s.mipAddr, s.format, s.dim, s.width, s.height, s.depth, s.levels, s.pitch, s.tileMode, s.swizzle);
}

// the C's loader: the same but for its memory
static texld_t as_c(const texld_t& o)
{
	texld_t c = o;
	c.inputData = s_mem_c + (o.inputData - s_mem_o);
	return c;
}

static void fill(uint8_t* p, size_t n)
{
	for (size_t i = 0; i < n; i += 4)
	{
		uint32_t v = rnd();
		memcpy(p + i, &v, (n - i) < 4 ? (n - i) : 4);
	}
}

static void test_surfaces(int rounds)
{
	static uint8_t* oc = (uint8_t*)malloc(0x1000000);
	static uint8_t* oo = (uint8_t*)malloc(0x1000000);
	int done = 0;
	for (int r = 0; r < rounds; r++)
	{
		surface s;
		if (!make_surface(s))
			continue;
		uint32_t mip = rnd() % s.levels;
		uint32_t depth = s.dim == 2 ? (s.depth >> mip ? s.depth >> mip : 1) : s.depth;
		uint32_t slice = rnd() % depth;
		texld_t ld;
		begin(&ld, s, slice, mip);
		uint32_t bytes = ld.bpp / 8;
		if (bytes != 1 && bytes != 2 && bytes != 4 && bytes != 8 && bytes != 16)
			continue;
		if ((uint64_t)(ld.inputData - s_mem_o) + 2ull * s.size > MEM)
			continue;
		bool comp = compressed_fmt(s.format);
		ld.decodedTexelCountX = comp ? (ld.width + 3) / 4 : ld.width;
		ld.decodedTexelCountY = comp ? (ld.height + 3) / 4 : ld.height;
		if (rnd() % 4 == 0)
			ld.decodedTexelCountX += rnd() % 16;
		size_t out = (size_t)ld.decodedTexelCountX * ld.decodedTexelCountY * bytes;
		if (out > 0x1000000)
			continue;
		texld_t lc = as_c(ld);
		// where texels lie
		for (int i = 0; i < 16; i++)
		{
			int32_t x = (int32_t)(rnd() % ld.width), y = (int32_t)(rnd() % ld.height);
			CHECK(texld_get_input(&lc, x, y) - s_mem_c == oracle_get_input(&ld, x, y) - s_mem_o, "round %d input %d,%d", r, x, y);
			CHECK(texld_get_input_linear(&lc, x, y) - s_mem_c == oracle_get_input(&ld, x, y) - s_mem_o || ((uint32_t)ld.tileMode != 0 && (uint32_t)ld.tileMode != 1), "round %d linear input", r);
		}
		// the level into an image (the memories the same, random from the start)
		memset(oc, 0xA5, out);
		memset(oo, 0xA5, out);
		texld_copy(&lc, oc, bytes, comp, 0);
		oracle_copy(&ld, oo, bytes, comp, 0);
		CHECK(!memcmp(oc, oo, out), "round %d decode fmt %03x tm %u (%u) %ux%u mip %u slice %u dim %u", r, s.format, s.tileMode, (uint32_t)ld.tileMode, s.width, s.height, mip, slice, s.dim);
		// and an image into the level
		fill(oc, out);
		memcpy(oo, oc, out);
		texld_copy(&lc, oc, bytes, comp, 1);
		oracle_copy(&ld, oo, bytes, comp, 1);
		CHECK(!memcmp(s_mem_c + IMAGE, s_mem_o + IMAGE, 3 * s.size), "round %d encode fmt %03x tm %u", r, s.format, s.tileMode);
		memcpy(s_mem_c + IMAGE, s_mem_o + IMAGE, 3 * s.size);
		done++;
	}
	CHECK(done > rounds / 3, "%d surfaces", done);
}

// the 5551 decoders, which convert each texel as they copy it: the C copies
// the texels, then converts them
static void test_5551(int rounds)
{
	static uint8_t* oc = (uint8_t*)malloc(0x1000000);
	static uint8_t* oo = (uint8_t*)malloc(0x1000000);
	static const uint32_t f16[] = { 0x00A, 0x00B, 0x008, 0x005 };
	int done = 0;
	for (int r = 0; r < rounds; r++)
	{
		surface s;
		if (!make_surface(s))
			continue;
		s.format = f16[rnd() % 4];
		addrlib_surface_t info;
		addrlib_surface_info(s.format, s.width, s.height, s.depth, s.dim, s.tileMode, 0, 0, &info, 0, 0);
		s.pitch = info.pitch;
		s.size = (uint32_t)info.surfSize;
		if (s.size == 0 || IMAGE + 4ull * s.size + 0x10000 > MEM)
			continue;
		s.mipAddr = (IMAGE + s.size + 0x1FFF) & ~0xFFFu;
		uint32_t mip = rnd() % s.levels;
		texld_t ld;
		begin(&ld, s, s.dim == 2 ? 0 : rnd() % s.depth, mip);
		if (ld.bpp != 16 || (uint64_t)(ld.inputData - s_mem_o) + 2ull * s.size > MEM)
			continue;
		ld.decodedTexelCountX = ld.width;
		ld.decodedTexelCountY = ld.height;
		size_t out = (size_t)ld.width * ld.height * 2;
		texld_t lc = as_c(ld);
		int kind = rnd() & 1;
		memset(oc, 0xA5, out);
		memset(oo, 0xA5, out);
		texld_copy(&lc, oc, 2, 0, 0);
		texld_convert_5551(&lc, oc, kind);
		oracle_copy_5551(&ld, oo, kind);
		CHECK(!memcmp(oc, oo, out), "round %d 5551 kind %d tm %u %ux%u", r, kind, s.tileMode, s.width, s.height);
		done++;
	}
	CHECK(done > rounds / 3, "%d 5551 levels", done);
}

// a format of the texel (block) size each texdec kind decodes
static uint32_t kind_format(int kind)
{
	static const uint32_t f[TEXDEC_COUNT] = { 0x01A, 0x01F, 0x002, 0x002, 0x002, 0x002, 0x00B, 0x00B, 0x008, 0x008, 0x00A, 0x00A, 0x00A,
		0x031, 0x032, 0x033, 0x034, 0x035, 0x035, 0x031, 0x032, 0x033, 0x031, 0x034, 0x035 };
	return f[kind];
}

// a random level of a kind's format, begun, its texel counts the decoders'
static bool decoder_level(int kind, surface& s, texld_t* ld)
{
	if (!make_surface(s))
		return false;
	s.format = kind_format(kind);
	addrlib_surface_t info;
	addrlib_surface_info(s.format, s.width, s.height, s.depth, s.dim, s.tileMode, 0, 0, &info, 0, 0);
	s.pitch = info.pitch;
	s.size = (uint32_t)info.surfSize;
	if (s.size == 0 || IMAGE + 4ull * s.size + 0x10000 > MEM)
		return false;
	s.mipAddr = (IMAGE + s.size + 0x1FFF) & ~0xFFFu;
	uint32_t mip = rnd() % s.levels;
	begin(ld, s, s.dim == 2 ? 0 : rnd() % s.depth, mip);
	if ((uint64_t)(ld->inputData - s_mem_o) + 2ull * s.size > MEM)
		return false;
	ld->decodedTexelCountX = ld->width;
	ld->decodedTexelCountY = ld->height;
	return (size_t)ld->width * ld->height * 16 <= 0x1000000 - 64;
}

// every decoder that converts its texels, level by level, and the image
// untouched past its end
static void test_decoders(int rounds)
{
	static uint8_t* oc = (uint8_t*)malloc(0x1000000);
	static uint8_t* oo = (uint8_t*)malloc(0x1000000);
	int done[TEXDEC_COUNT] = { 0 };
	for (int r = 0; r < rounds; r++)
	{
		int kind = (int)(rnd() % TEXDEC_COUNT);
		surface s;
		texld_t ld;
		if (!decoder_level(kind, s, &ld))
			continue;
		// the C falls back to texel by texel where its image's rows are not
		// the level's
		if (kind < TEXDEC_BC1_FLOAT && rnd() % 8 == 0)
			ld.decodedTexelCountX += 1 + rnd() % 8;
		texld_t lc = as_c(ld);
		uint32_t ob = oracle_decoded_bytes(kind, &ld);
		size_t out = (size_t)ld.width * ld.height * ob;
		memset(oc, 0xA5, out + 64);
		memset(oo, 0xA5, out + 64);
		texdec_decode(kind, &lc, oc);
		oracle_decode(kind, &ld, oo);
		CHECK(!memcmp(oc, oo, out + 64), "round %d kind %d tm %u %ux%u (%d)", r, kind, s.tileMode, ld.width, ld.height, ld.decodedTexelCountX);
		if (kind == TEXDEC_ZERO32 || kind == TEXDEC_ZERO64)
		{
			// the other decoders of the kind: X24_G8_UINT and NullData32
			// as R24_X8; the 10_10_10_2 ones wrote a row's first texel only,
			// the rest of it left as the buffer was, and now write all zero
			for (int w = kind == TEXDEC_ZERO32 ? 0 : 2; w < (kind == TEXDEC_ZERO32 ? 2 : 4); w++)
			{
				memset(oo, 0xA5, out + 64);
				oracle_decode_zero(w, &ld, oo);
				if (w < 2)
					CHECK(!memcmp(oc, oo, out + 64), "round %d zero %d", r, w);
				else
					for (int32_t y = 0; y < ld.height; y++)
						CHECK(!memcmp(oo + (size_t)y * ld.width * 8, oc, 2) && oo[(size_t)y * ld.width * 8 + 2] == 0xA5, "round %d zero %d row %d", r, w, y);
			}
		}
		done[kind]++;
	}
	for (int k = 0; k < TEXDEC_COUNT; k++)
		CHECK(done[k] > rounds / TEXDEC_COUNT / 4, "kind %d: %d levels", k, done[k]);
}

// the BC blocks as floats, every kind of endpoint order, and the 5551 packing
static void test_blocks(int rounds)
{
	typedef void (*blockfn)(const uint8_t*, float*);
	static const blockfn c[6] = { texdec_bc1_float, texdec_bc2_float, texdec_bc3_float, texdec_bc4_float, texdec_bc5_float, texdec_bc5_snorm_float };
	static const int floats[6] = { 64, 64, 64, 16, 32, 32 };
	for (int r = 0; r < rounds; r++)
	{
		uint8_t in[16];
		fill(in, 16);
		// equal endpoints now and then
		if (rnd() % 8 == 0)
		{
			in[1] = in[0];
			in[9] = in[8];
			in[2] = in[0];
			in[3] = in[1];
			in[10] = in[8];
			in[11] = in[9];
		}
		int w = (int)(rnd() % 6);
		float fc[64], fo[64];
		memset(fc, 0x5A, sizeof(fc));
		memset(fo, 0x5A, sizeof(fo));
		c[w](in, fc);
		oracle_block(w, in, fo);
		CHECK(!memcmp(fc, fo, sizeof(fc)), "block %d kind %d", r, w);
		(void)floats;
	}
	// every level of each channel as 5551, and random pixels
	for (uint32_t c = 0; c < 256; c++)
		for (int ch = 0; ch < 4; ch++)
		{
			uint32_t v = (rnd() & ~(0xFFu << (ch * 8))) | (c << (ch * 8));
			CHECK(texdec_pack5551(v) == oracle_pack5551(v), "5551 %08x", v);
		}
	for (int r = 0; r < 100000; r++)
	{
		uint32_t v = rnd();
		CHECK(texdec_pack5551(v) == oracle_pack5551(v), "5551 %08x", v);
	}
}

// the readback's formats, linear and tiled
static const uint32_t rb_formats[] = { 0x01A, 0x41A, 0x01F, 0x820, 0x80E, 0x122, 0x322, 0x823, 0x007, 0x005, 0x001, 0x00E, 0x81A, 0x01D };

static void test_readback(int rounds)
{
	static uint8_t* lin = (uint8_t*)malloc(0x1000000);
	fill(lin, 0x1000000);
	int done = 0;
	for (int r = 0; r < rounds; r++)
	{
		surface s;
		if (!make_surface(s))
			continue;
		s.format = rb_formats[rnd() % (sizeof(rb_formats) / sizeof(rb_formats[0]))];
		if (rnd() & 1)
			s.tileMode = 1;
		addrlib_surface_t info;
		addrlib_surface_info(s.format, s.width, s.height, s.depth, s.dim, s.tileMode, 0, 0, &info, 0, 0);
		s.pitch = info.pitch;
		s.size = (uint32_t)info.surfSize;
		if (s.size == 0 || IMAGE + 4ull * s.size + 0x10000 > MEM)
			continue;
		s.mipAddr = (IMAGE + s.size + 0x1FFF) & ~0xFFFu;
		uint32_t mip = rnd() % s.levels;
		uint32_t slice = rnd() % s.depth;
		if (s.dim == 2)
			slice = 0;
		texld_t ld;
		begin(&ld, s, slice, mip);
		if ((uint64_t)(ld.inputData - s_mem_o) + 2ull * s.size > MEM)
			continue;
		uint32_t pitch = (uint32_t)ld.width * 16 + (rnd() % 4) * 4;
		if ((size_t)pitch * ld.height > 0x1000000)
			continue;
		texld_t lc = as_c(ld);
		// the dispatch as LatteTextureLoader.cpp has it
		if (s.tileMode == 1)
		{
			switch (s.format)
			{
			case 0x01A: case 0x41A: texld_write_linear_rows(&lc, lin, pitch, 4); break;
			case 0x01F: texld_write_linear_rows(&lc, lin, pitch, 8); break;
			case 0x122: case 0x322: case 0x823: texld_write_linear_texels(&lc, lin, pitch, 16); break;
			case 0x80E: texld_write_linear_texels(&lc, lin, pitch, 4); break;
			case 0x820: texld_write_linear_texels(&lc, lin, pitch, 8); break;
			case 0x007: case 0x005: texld_write_linear_rows(&lc, lin, pitch, 2); break;
			}
		}
		else if ((s.format & 0x3F) == 0x1A || (s.format & 0x3F) == 0x0E)
			texld_write_texels(&lc, lin, pitch, 4);
		oracle_readback(&ld, s.format, s.tileMode, lin, pitch);
		CHECK(!memcmp(s_mem_c + IMAGE, s_mem_o + IMAGE, 3 * s.size), "round %d readback fmt %03x tm %u %ux%u", r, s.format, s.tileMode, s.width, s.height);
		memcpy(s_mem_c + IMAGE, s_mem_o + IMAGE, 3 * s.size);
		done++;
	}
	CHECK(done > rounds / 3, "%d readbacks", done);
}

// the C against the C++ on a few large levels
static void bench(void)
{
	struct { uint32_t format, tm, w, h; const char* name; } cases[] = {
		{ 0x01A, 4, 1024, 1024, "RGBA8 2D thin1" }, { 0x01F, 4, 1024, 512, "RGBA16 2D thin1" },
		{ 0x031, 4, 2048, 2048, "BC1 2D thin1" }, { 0x033, 4, 2048, 2048, "BC3 2D thin1" },
		{ 0x007, 4, 1024, 1024, "RG8 2D thin1" }, { 0x001, 4, 2048, 1024, "R8 2D thin1" },
		{ 0x01A, 2, 512, 512, "RGBA8 1D thin1" }, { 0x01A, 1, 1024, 1024, "RGBA8 linear" },
		{ 0x01A, 7, 256, 256, "RGBA8 2D thick" },
	};
	static uint8_t* out = (uint8_t*)malloc(0x1000000);
	for (auto& k : cases)
	{
		surface s = { k.format, 1, k.w, k.h, 1, 1, 0, k.tm, 0, 0, 0 };
		if (k.tm == 7)
		{
			s.dim = 2;
			s.depth = 4;
		}
		addrlib_surface_info(s.format, s.width, s.height, s.depth, s.dim, s.tileMode, 0, 0, (addrlib_surface_t*)out, 0, 0);
		addrlib_surface_t info;
		addrlib_surface_info(s.format, s.width, s.height, s.depth, s.dim, s.tileMode, 0, 0, &info, 0, 0);
		s.pitch = info.pitch;
		s.size = (uint32_t)info.surfSize;
		s.mipAddr = IMAGE + s.size;
		texld_t ld;
		begin(&ld, s, 0, 0);
		bool comp = compressed_fmt(k.format);
		ld.decodedTexelCountX = comp ? (ld.width + 3) / 4 : ld.width;
		ld.decodedTexelCountY = comp ? (ld.height + 3) / 4 : ld.height;
		texld_t lc = as_c(ld);
		uint32_t bytes = ld.bpp / 8;
		double tc = 1e30, to = 1e30;
		for (int rep = 0; rep < 20; rep++)
			for (int side = 0; side < 2; side++)
			{
				bool c = (side ^ (rep & 1)) != 0;
				auto t0 = std::chrono::steady_clock::now();
				for (int i = 0; i < 4; i++)
				{
					if (c)
						texld_copy(&lc, out, bytes, comp, 0);
					else
						oracle_copy(&ld, out, bytes, comp, 0);
				}
				double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 4;
				if (c)
					tc = t < tc ? t : tc;
				else
					to = t < to ? t : to;
			}
		printf("%-16s C %8.1f us  C++ %8.1f us\n", k.name, tc * 1e6, to * 1e6);
	}
	// the decoders that convert texels
	struct { int kind; uint32_t tm, w, h; const char* name; } dcases[] = {
		{ TEXDEC_R4G4B4A4_TO_RGBA8, 4, 1024, 1024, "RGBA4 to RGBA8" }, { TEXDEC_R5G6B5_TO_RGBA8, 4, 1024, 1024, "565 to RGBA8" },
		{ TEXDEC_A1B5G5R5_VULKAN, 4, 1024, 1024, "5551 vulkan" }, { TEXDEC_R4G4_TO_RG8, 4, 1024, 1024, "RG4 to RG8" },
		{ TEXDEC_R5G6B5_SWAP_RB, 2, 1024, 1024, "565 swap 1D" }, { TEXDEC_R4G4B4A4, 1, 1024, 1024, "RGBA4 linear" },
		{ TEXDEC_BC1_RGBA8, 4, 2048, 2048, "BC1 to RGBA8" }, { TEXDEC_BC3_RGBA8, 4, 2048, 1024, "BC3 to RGBA8" },
		{ TEXDEC_BC1_RGB5A1, 4, 2048, 2048, "BC1 to 5551" }, { TEXDEC_BC5_RG8, 4, 2048, 2048, "BC5 to RG8" },
		{ TEXDEC_BC1_FLOAT, 4, 1024, 512, "BC1 to float" }, { TEXDEC_BC3_FLOAT, 4, 1024, 512, "BC3 to float" },
		{ TEXDEC_BC5_FLOAT, 4, 1024, 1024, "BC5 to float" }, { TEXDEC_ZERO64, 4, 1024, 1024, "zero64" },
	};
	for (auto& k : dcases)
	{
		surface s = { kind_format(k.kind), 1, k.w, k.h, 1, 1, 0, k.tm, 0, 0, 0 };
		addrlib_surface_t info;
		addrlib_surface_info(s.format, s.width, s.height, s.depth, s.dim, s.tileMode, 0, 0, &info, 0, 0);
		s.pitch = info.pitch;
		s.size = (uint32_t)info.surfSize;
		s.mipAddr = IMAGE + s.size;
		texld_t ld;
		begin(&ld, s, 0, 0);
		ld.decodedTexelCountX = ld.width;
		ld.decodedTexelCountY = ld.height;
		texld_t lc = as_c(ld);
		double tc = 1e30, to = 1e30;
		for (int rep = 0; rep < 20; rep++)
			for (int side = 0; side < 2; side++)
			{
				bool c = (side ^ (rep & 1)) != 0;
				auto t0 = std::chrono::steady_clock::now();
				for (int i = 0; i < 4; i++)
				{
					if (c)
						texdec_decode(k.kind, &lc, out);
					else
						oracle_decode(k.kind, &ld, out);
				}
				double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 4;
				if (c)
					tc = t < tc ? t : tc;
				else
					to = t < to ? t : to;
			}
		printf("%-16s C %8.1f us  C++ %8.1f us\n", k.name, tc * 1e6, to * 1e6);
	}
}

int main(int argc, char** argv)
{
	fill(s_mem_o, MEM);
	memcpy(s_mem_c, s_mem_o, MEM);
	if (argc > 1 && !strcmp(argv[1], "bench"))
	{
		bench();
		return 0;
	}
	test_surfaces(6000);
	test_readback(3000);
	test_5551(2000);
	test_decoders(8000);
	test_blocks(200000);
	printf("texld: %d checks, %d failures\n", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
