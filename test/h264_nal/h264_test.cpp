// H.264 bitstream reading in C (src/Cafe/OS/libs/h264_avc/h264_nal.c) against
// Cemu's C++ as it was (oracle_*): random sequence parameter sets written bit
// by bit (some corrupted or cut short) read by both SPS parsers; random NAL
// unit streams split, read and scanned for an IDR and a decode unit. The C
// gets its streams in buffers of their exact size (under ASan, any read past
// one is caught); the old code, which looked past the end, gets them with
// zero bytes after. Where the old parser misread the spec (picture order
// count type 1, a VUI's overscan flag, 4:4:4 scaling lists, an HRD past 32
// CPBs) the C is checked against what was written instead.
#include <cstdio>
#include <cstring>
#include <vector>

#include "Cafe/OS/libs/h264_avc/h264_nal.h"

#include "oracle.h"

static int failures;
static unsigned long compared, valid_sps, cross_checked;

#define CHECK(x, ...)                                               \
	do                                                              \
	{                                                               \
		compared++;                                                 \
		if (!(x) && failures++ < 20)                                \
		{                                                           \
			fprintf(stderr, "%s:%d: %s: ", __FILE__, __LINE__, #x); \
			fprintf(stderr, __VA_ARGS__);                           \
			fprintf(stderr, "\n");                                  \
		}                                                           \
	} while (0)

static uint32_t rng_state = 0x6C8E9CF5u;
static uint32_t rnd()
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state;
}

struct bit_writer
{
	std::vector<uint8_t> bytes;
	unsigned bit = 0;

	void put(uint32_t v, unsigned n)
	{
		for (unsigned i = n; i-- > 0;)
		{
			if (bit == 0)
				bytes.push_back(0);
			bytes.back() |= (uint8_t)(((v >> i) & 1) << (7 - bit));
			bit = (bit + 1) & 7;
		}
	}
	void ue(uint32_t v)
	{
		const uint64_t x = (uint64_t)v + 1;
		unsigned len = 0;
		while ((x >> len) > 1)
			len++;
		put(0, len);
		put((uint32_t)x, len + 1);
	}
	void se(int32_t v)
	{
		ue(v <= 0 ? (uint32_t)(-2 * (int64_t)v) : (uint32_t)(2 * v - 1));
	}
	void trailing()
	{
		put(1, 1);
		while (bit)
			put(0, 1);
	}
};

// emulation prevention bytes put in, as an encoder does
static std::vector<uint8_t> escape(const std::vector<uint8_t>& in)
{
	std::vector<uint8_t> out;
	unsigned zeros = 0;
	for (uint8_t b : in)
	{
		if (zeros >= 2 && b <= 3)
		{
			out.push_back(3);
			zeros = 0;
		}
		out.push_back(b);
		zeros = b == 0 ? zeros + 1 : 0;
	}
	return out;
}

struct sps_case
{
	std::vector<uint8_t> rbsp;
	bool old_reads_it;			// none of the cases the old parser got wrong
	bool corrupted;
	uint8_t profile;
	uint32_t chroma;
	uint32_t poc_type;
	uint32_t width_mbs_minus1, height_units_minus1;
	uint8_t frame_mbs_only, cropping;
	uint32_t crop[4];
};

static uint32_t small_ue()
{
	switch (rnd() % 8)
	{
	case 0: return rnd() % 100000;
	case 1: return rnd() % 40;
	default: return rnd() % 6;
	}
}

static void write_scaling_list(bit_writer& w, unsigned size)
{
	int32_t last = 8, next = 8;
	for (unsigned j = 0; j < size; j++)
	{
		if (next != 0)
		{
			const int32_t delta = rnd() % 8 == 0 ? -last : (int32_t)(rnd() % 17) - 8;
			w.se(delta);
			next = (last + delta + 256) % 256;
		}
		if (next != 0)
			last = next;
	}
}

static void write_hrd(bit_writer& w, uint32_t cpb_cnt_minus1)
{
	w.ue(cpb_cnt_minus1);
	w.put(rnd() & 15, 4);
	w.put(rnd() & 15, 4);
	for (uint32_t i = 0; i <= cpb_cnt_minus1; i++)
	{
		w.ue(small_ue());
		w.ue(small_ue());
		w.put(rnd() & 1, 1);
	}
	w.put(rnd() & 0xFFFFF, 20);
}

static sps_case make_sps()
{
	static const uint8_t profiles[] = {66, 77, 88, 100, 100, 110, 122, 244, 44, 83, 86, 118, 128, 134, 135, 138, 139, 66, 77, 100};
	sps_case c{};
	bit_writer w;
	c.old_reads_it = true;
	c.profile = profiles[rnd() % sizeof(profiles)];
	w.put(c.profile, 8);
	w.put(rnd() & 0xFF, 8);
	w.put(rnd() % 4 ? 0x29 : rnd() & 0xFF, 8);
	w.ue(rnd() % 4 ? 0 : small_ue());
	const bool high = c.profile == 100 || c.profile == 110 || c.profile == 122 || c.profile == 244 || c.profile == 44 ||
					  c.profile == 83 || c.profile == 86 || c.profile == 118 || c.profile == 128 || c.profile == 134 ||
					  c.profile == 135 || c.profile == 138 || c.profile == 139;
	c.chroma = 1;
	if (high)
	{
		c.chroma = rnd() % 4 ? 1 : rnd() % 4;
		w.ue(c.chroma);
		if (c.chroma == 3)
			w.put(rnd() & 1, 1);
		w.ue(rnd() % 3);
		w.ue(rnd() % 3);
		w.put(rnd() & 1, 1);
		const bool scaling = rnd() % 4 == 0;
		w.put(scaling, 1);
		if (scaling)
		{
			if (c.chroma == 3)
				c.old_reads_it = false; // it stopped on an assert
			const unsigned lists = c.chroma == 3 ? 12 : 8;
			for (unsigned i = 0; i < lists; i++)
			{
				const bool present = rnd() % 2;
				w.put(present, 1);
				if (present)
					write_scaling_list(w, i < 6 ? 16 : 64);
			}
		}
	}
	w.ue(rnd() % 8 ? rnd() % 13 : small_ue());
	c.poc_type = rnd() % 8 == 0 ? 1 : (rnd() % 2 ? 0 : 2);
	w.ue(c.poc_type);
	if (c.poc_type == 0)
		w.ue(rnd() % 8 ? rnd() % 13 : small_ue());
	else if (c.poc_type == 1)
	{
		c.old_reads_it = false; // it left type 1's fields in the stream
		w.put(rnd() & 1, 1);
		w.se((int32_t)(rnd() % 9) - 4);
		w.se((int32_t)(rnd() % 9) - 4);
		const uint32_t cycle = rnd() % 6;
		w.ue(cycle);
		for (uint32_t i = 0; i < cycle; i++)
			w.se((int32_t)(rnd() % 21) - 10);
	}
	w.ue(rnd() % 8 ? rnd() % 17 : small_ue());
	w.put(rnd() & 1, 1);
	c.width_mbs_minus1 = rnd() % 8 ? rnd() % 120 : small_ue();
	c.height_units_minus1 = rnd() % 8 ? rnd() % 68 : small_ue();
	w.ue(c.width_mbs_minus1);
	w.ue(c.height_units_minus1);
	c.frame_mbs_only = rnd() % 4 != 0;
	w.put(c.frame_mbs_only, 1);
	if (!c.frame_mbs_only)
		w.put(rnd() & 1, 1);
	w.put(rnd() & 1, 1);
	c.cropping = rnd() % 3 == 0;
	w.put(c.cropping, 1);
	if (c.cropping)
		for (int i = 0; i < 4; i++)
		{
			c.crop[i] = rnd() % 4 ? rnd() % 9 : small_ue();
			w.ue(c.crop[i]);
		}
	const bool vui = rnd() % 2;
	w.put(vui, 1);
	if (vui)
	{
		const bool ar = rnd() % 2;
		w.put(ar, 1);
		if (ar)
		{
			const uint32_t idc = rnd() % 3 ? 255 : rnd() & 0xFF;
			w.put(idc, 8);
			if (idc == 255)
				w.put(rnd(), 32);
		}
		const bool overscan = rnd() % 8 == 0;
		w.put(overscan, 1);
		if (overscan)
		{
			c.old_reads_it = false; // it did not read overscan_appropriate_flag
			w.put(rnd() & 1, 1);
		}
		const bool signal = rnd() % 2;
		w.put(signal, 1);
		if (signal)
		{
			w.put(rnd() & 15, 4);
			const bool colour = rnd() % 2;
			w.put(colour, 1);
			if (colour)
				w.put(rnd() & 0xFFFFFF, 24);
		}
		const bool loc = rnd() % 4 == 0;
		w.put(loc, 1);
		if (loc)
		{
			w.ue(rnd() % 6);
			w.ue(rnd() % 6);
		}
		const bool timing = rnd() % 2;
		w.put(timing, 1);
		if (timing)
		{
			w.put(rnd(), 32);
			w.put(rnd(), 32);
			w.put(rnd() & 1, 1);
		}
		const bool nal_hrd = rnd() % 4 == 0, vcl_hrd = rnd() % 4 == 0;
		w.put(nal_hrd, 1);
		if (nal_hrd)
			write_hrd(w, rnd() % 4);
		w.put(vcl_hrd, 1);
		if (vcl_hrd)
			write_hrd(w, rnd() % 4);
		if (nal_hrd || vcl_hrd)
			w.put(rnd() & 1, 1);
		w.put(rnd() & 1, 1);
		const bool restriction = rnd() % 2;
		w.put(restriction, 1);
		if (restriction)
		{
			w.put(rnd() & 1, 1);
			for (int i = 0; i < 6; i++)
				w.ue(rnd() % 17);
		}
	}
	w.trailing();
	c.rbsp = w.bytes;
	// at times spoiled: a bit flipped, cut short, a byte added
	switch (rnd() % 10)
	{
	case 0:
		if (!c.rbsp.empty())
			c.rbsp[rnd() % c.rbsp.size()] ^= (uint8_t)(1u << (rnd() % 8));
		c.corrupted = true;
		break;
	case 1:
		if (c.rbsp.size() > 1)
			c.rbsp.resize(1 + rnd() % (c.rbsp.size() - 1));
		c.corrupted = true;
		break;
	case 2:
		c.rbsp.push_back((uint8_t)rnd());
		c.corrupted = true;
		break;
	default:
		break;
	}
	// a corrupted SPS may read as one the old parser got wrong
	if (c.corrupted)
		c.old_reads_it = false;
	return c;
}

static std::vector<uint8_t> padded(const std::vector<uint8_t>& v)
{
	std::vector<uint8_t> p(v);
	p.resize(v.size() + 16, 0);
	return p;
}

static void test_sps(unsigned count)
{
	for (unsigned i = 0; i < count; i++)
	{
		sps_case c = make_sps();
		// what a game's stream holds: emulation prevention put in
		const std::vector<uint8_t> esc = escape(c.rbsp);
		std::vector<uint8_t> exact(esc);
		std::vector<uint8_t> pad = padded(esc);
		h264_sps_t s;
		oracle_sps o;
		const bool cr = h264_sps_parse(exact.data(), (uint32_t)exact.size(), &s);
		if (c.old_reads_it)
		{
			const bool orr = oracle_sps_parse(pad.data(), (uint32_t)esc.size(), o);
			CHECK(cr == orr, "SPS %u: C %d old %d", i, cr, orr);
			if (cr && orr)
				CHECK(s.profile_idc == o.profile_idc && s.constraint == o.constraint && s.level_idc == o.level_idc
						  && s.chroma_format_idc == o.chroma_format_idc && s.separate_colour_plane_flag == o.separate_colour_plane_flag
						  && s.bit_depth_luma_minus8 == o.bit_depth_luma_minus8 && s.bit_depth_chroma_minus8 == o.bit_depth_chroma_minus8
						  && s.qpprime_y_zero_transform_bypass_flag == o.qpprime_y_zero_transform_bypass_flag
						  && s.seq_scaling_matrix_present_flag == o.seq_scaling_matrix_present_flag
						  && s.log2_max_frame_num_minus4 == o.log2_max_frame_num_minus4 && s.pic_order_cnt_type == o.pic_order_cnt_type
						  && s.log2_max_pic_order_cnt_lsb_minus4 == o.log2_max_pic_order_cnt_lsb_minus4
						  && s.num_ref_frames == o.num_ref_frames && s.gaps_in_frame_num_value_allowed_flag == o.gaps_in_frame_num_value_allowed_flag
						  && s.pic_width_in_mbs_minus1 == o.pic_width_in_mbs_minus1
						  && s.pic_height_in_map_units_minus1 == o.pic_height_in_map_units_minus1
						  && s.frame_mbs_only_flag == o.frame_mbs_only_flag && s.mb_adaptive_frame_field_flag == o.mb_adaptive_frame_field_flag
						  && s.direct_8x8_inference_flag == o.direct_8x8_inference_flag && s.frame_cropping_flag == o.frame_cropping_flag
						  && s.frame_crop_left_offset == o.frame_crop_left_offset && s.frame_crop_right_offset == o.frame_crop_right_offset
						  && s.frame_crop_top_offset == o.frame_crop_top_offset && s.frame_crop_bottom_offset == o.frame_crop_bottom_offset,
					  "SPS %u fields differ", i);
		}
		else if (!c.corrupted)
		{
			// read as written, where the old parser misread it
			cross_checked++;
			CHECK(cr, "SPS %u (poc %u, chroma %u) refused", i, c.poc_type, c.chroma);
			CHECK(!cr || (s.pic_width_in_mbs_minus1 == c.width_mbs_minus1 && s.pic_height_in_map_units_minus1 == c.height_units_minus1
						  && s.frame_mbs_only_flag == c.frame_mbs_only && s.frame_cropping_flag == c.cropping
						  && (!c.cropping || (s.frame_crop_left_offset == c.crop[0] && s.frame_crop_right_offset == c.crop[1]
											  && s.frame_crop_top_offset == c.crop[2] && s.frame_crop_bottom_offset == c.crop[3]))),
				  "SPS %u geometry differs from what was written", i);
		}
		if (cr)
			valid_sps++;
		// a byte after the trailing bits: not an SPS
		if (!c.corrupted)
		{
			std::vector<uint8_t> more(esc);
			more.push_back((uint8_t)(1 + rnd() % 255));
			CHECK(!h264_sps_parse(more.data(), (uint32_t)more.size(), &s), "SPS %u with a byte after it taken", i);
		}

		// H264DECGetImageSize's reading, its stream unescaped as it reads it
		{
			std::vector<uint8_t> raw(c.rbsp);
			std::vector<uint8_t> rawpad = padded(c.rbsp);
			h264_rbsp_t r;
			uint32_t cw, ch, ow, oh;
			uint8_t cf, of;
			h264_rbsp_init(&r, raw.data(), (uint32_t)raw.size(), false);
			const bool ci = h264_sps_image_size(&r, &cw, &ch, &cf);
			const bool oi = oracle_image_size(rawpad.data(), (uint32_t)raw.size(), &ow, &oh, &of);
			CHECK(ci == oi && (!ci || (cw == ow && ch == oh && cf == of)), "image size %u: C %d %ux%u, old %d %ux%u", i, ci,
				  cw, ch, oi, ow, oh);
			// the two readings agree on the geometry of an SPS both take
			if (ci && cr)
				CHECK(cw == 16 * (s.pic_width_in_mbs_minus1 + 1) && ch == 16 * (s.pic_height_in_map_units_minus1 + 1)
						  && cf == s.frame_mbs_only_flag,
					  "SPS %u: the two readings' geometry differs", i);
		}
	}
}

// a stream of NAL units: start codes of 3 and 4 bytes, runs of zeros,
// emulation bytes, a tail of zeros
static std::vector<uint8_t> make_stream()
{
	std::vector<uint8_t> v;
	const unsigned units = rnd() % 8;
	if (rnd() % 4 == 0)
		for (unsigned i = rnd() % 4; i; i--)
			v.push_back((uint8_t)rnd());
	for (unsigned u = 0; u < units; u++)
	{
		if (rnd() % 2)
			v.push_back(0);
		v.push_back(0);
		v.push_back(0);
		v.push_back(1);
		static const uint8_t types[] = {0x65, 0x41, 0x67, 0x68, 0x06, 0x09, 0x0A, 0x01, 0x05, 0x25, 0x85, 0x0E, 0x14, 0x61};
		v.push_back(rnd() % 8 ? types[rnd() % sizeof(types)] : (uint8_t)rnd());
		const unsigned len = rnd() % 4 ? rnd() % 24 : rnd() % 300;
		for (unsigned i = 0; i < len; i++)
		{
			switch (rnd() % 12)
			{
			case 0: v.push_back(0); v.push_back(0); v.push_back(3); break;
			case 1: v.push_back(0); v.push_back(0); break;
			default: v.push_back((uint8_t)rnd()); break;
			}
		}
	}
	switch (rnd() % 6)
	{
	case 0: v.push_back(0); v.push_back(0); v.push_back(0); break;
	case 1: v.push_back(0); v.push_back(0); break;
	case 2: v.push_back(0); v.push_back(0); v.push_back(1); break;
	default: break;
	}
	return v;
}

static unsigned c_split(const uint8_t* data, uint32_t length, bool must_end, unsigned max, oracle_unit* units)
{
	h264_nal_t nal;
	h264_rbsp_t rbsp;
	unsigned n = 0;
	h264_nal_init(&nal, data, length);
	while (n < max && h264_nal_next(&nal, &rbsp, must_end))
	{
		oracle_unit& u = units[n++];
		u.offset = (int32_t)(rbsp.data - data);
		u.length = (int32_t)rbsp.length;
		u.hash = 2166136261u;
		for (int k = 0; k < 24; k++)
		{
			uint32_t v;
			switch (k % 4)
			{
			case 0: v = h264_rbsp_bit(&rbsp); break;
			case 1: v = h264_rbsp_ue(&rbsp); break;
			case 2: v = (uint32_t)h264_rbsp_se(&rbsp); break;
			default: v = h264_rbsp_bits(&rbsp, 7); break;
			}
			u.hash = (u.hash ^ v) * 16777619u;
		}
		u.end = h264_rbsp_end(&rbsp);
		if (h264_nal_end(&nal))
			break;
	}
	return n;
}

static void test_streams(unsigned count)
{
	for (unsigned i = 0; i < count; i++)
	{
		const std::vector<uint8_t> stream = make_stream();
		if (stream.empty())
			continue;
		std::vector<uint8_t> exact(stream);
		std::vector<uint8_t> pad = padded(stream);
		const uint32_t len = (uint32_t)stream.size();
		for (int must = 0; must < 2; must++)
		{
			oracle_unit ou[64], cu[64];
			const unsigned on = oracle_split(pad.data(), len, must, 64, ou);
			const unsigned cn = c_split(exact.data(), len, must, 64, cu);
			CHECK(on == cn, "stream %u: %u units old, %u C", i, on, cn);
			for (unsigned k = 0; k < on && k < cn; k++)
				CHECK(ou[k].offset == cu[k].offset && ou[k].length == cu[k].length && ou[k].hash == cu[k].hash
						  && ou[k].end == cu[k].end,
					  "stream %u unit %u: old %d+%d C %d+%d", i, k, ou[k].offset, ou[k].length, cu[k].offset, cu[k].length);
		}
		CHECK(oracle_is_idr(pad.data(), len) == h264_is_idr(exact.data(), len), "stream %u: IDR", i);
		const uint32_t offset = rnd() % 3 ? 0 : rnd() % (len + 2);
		uint32_t ol = 0, cl = 0;
		const uint32_t orr = oracle_decunit_length(pad.data(), len, offset, &ol);
		const int c = h264_decunit_length(exact.data(), len, offset, &cl);
		const uint32_t cs = c == H264_UNIT_OK ? 0 : c == H264_UNIT_INVALID_PARAM ? 0x1010000 : 0x1000000;
		CHECK(orr == cs && (c != H264_UNIT_OK || ol == cl), "stream %u offset %u: decode unit old %x/%u C %x/%u", i, offset,
			  orr, ol, cs, cl);
	}
}

// an x264 SPS (1280x720, high profile, VUI with timing) and one of 1920x1080
// with cropping, as encoders write them
static void test_known()
{
	static const uint8_t sps720[] = {0x64, 0x00, 0x1f, 0xac, 0xd9, 0x40, 0x50, 0x05, 0xbb, 0x01, 0x10, 0x00, 0x00, 0x03,
									 0x00, 0x10, 0x00, 0x00, 0x03, 0x03, 0xc0, 0xf1, 0x83, 0x19, 0x60};
	static const uint8_t sps1080[] = {0x64, 0x00, 0x28, 0xac, 0xd9, 0x40, 0x78, 0x02, 0x27, 0xe5, 0xc0, 0x5a, 0x80, 0x80,
									  0x80, 0xa0, 0x00, 0x00, 0x03, 0x00, 0x20, 0x00, 0x00, 0x07, 0x81, 0xe3, 0x06, 0x32, 0xc0};
	h264_sps_t s;
	std::vector<uint8_t> a(sps720, sps720 + sizeof(sps720)), b(sps1080, sps1080 + sizeof(sps1080));
	CHECK(h264_sps_parse(a.data(), (uint32_t)a.size(), &s) && s.pic_width_in_mbs_minus1 == 79
			  && s.pic_height_in_map_units_minus1 == 44 && s.frame_mbs_only_flag == 1 && !s.frame_cropping_flag,
		  "the 720p SPS");
	CHECK(h264_sps_parse(b.data(), (uint32_t)b.size(), &s) && s.pic_width_in_mbs_minus1 == 119
			  && s.pic_height_in_map_units_minus1 == 67 && s.frame_cropping_flag && s.frame_crop_bottom_offset == 4,
		  "the 1080p SPS");
}

// anything at all, on the C alone: no read past a stream (ASan), an answer
static void test_any(unsigned count)
{
	volatile uint32_t sink = 0;
	for (unsigned i = 0; i < count; i++)
	{
		std::vector<uint8_t> v(rnd() % 64);
		for (auto& b : v)
			b = rnd() % 3 ? (uint8_t)rnd() : 0;
		h264_sps_t s;
		uint32_t w, h, l = 0;
		uint8_t f;
		h264_rbsp_t r;
		sink += h264_sps_parse(v.data(), (uint32_t)v.size(), &s);
		h264_rbsp_init(&r, v.data(), (uint32_t)v.size(), rnd() % 2);
		sink += h264_sps_image_size(&r, &w, &h, &f);
		sink += h264_is_idr(v.data(), (uint32_t)v.size());
		sink += h264_decunit_length(v.data(), (uint32_t)v.size(), rnd() % 8, &l);
		oracle_unit u[64];
		sink += c_split(v.data(), (uint32_t)v.size(), rnd() % 2, 64, u);
	}
	(void)sink;
}

// emulation prevention: left out of a NAL unit's RBSP, read as it is where
// the caller reads raw bytes (H264DECGetImageSize)
static void test_emulation()
{
	static const uint8_t bytes[] = {0x00, 0x00, 0x03, 0x01, 0xFF};
	h264_rbsp_t r;
	h264_rbsp_init(&r, bytes, sizeof(bytes), true);
	CHECK(h264_rbsp_u8(&r) == 0 && h264_rbsp_u8(&r) == 0 && h264_rbsp_u8(&r) == 1 && h264_rbsp_u8(&r) == 0xFF
			  && h264_rbsp_end(&r),
		  "the emulation byte left out");
	h264_rbsp_init(&r, bytes, sizeof(bytes), false);
	CHECK(h264_rbsp_u8(&r) == 0 && h264_rbsp_u8(&r) == 0 && h264_rbsp_u8(&r) == 3 && h264_rbsp_u8(&r) == 1, "raw bytes read as they are");
}

int main()
{
	test_emulation();
	test_known();
	test_sps(300000);
	test_streams(300000);
	test_any(300000);
	printf("h264_nal: %lu values compared, %lu SPS read, %lu read as written where the old parser misread them\n",
		   compared, valid_sps, cross_checked);
	if (failures)
	{
		printf("h264_test: %d failure(s)\n", failures);
		return 1;
	}
	printf("h264_test: all passed\n");
	return 0;
}
