// The old H.264 reading (oracle_parser.h, oracle_parser.cpp, oracle_dec.inc)
// in namespace oracle over the core's precompiled header, with its asserts
// and logging stood in for, and flat calls into it for h264_test.cpp. Its
// streams come with zero bytes after them: the old reader looked past the
// end.
#include "Common/precompiled.h"

#include "oracle.h"

namespace oracle
{
	inline void cemu_assert(bool) {}
	inline void cemu_assert_debug(bool) {}
	inline void cemu_assert_suspicious() {}
	inline void cemu_assert_unimplemented() {}
	template<typename... T>
	bool cemuLog_log(T&&...)
	{
		return false;
	}
	template<typename... T>
	bool cemuLog_logDebug(T&&...)
	{
		return false;
	}

	enum class H264DEC_STATUS : uint32
	{
		SUCCESS = 0x0,
		BAD_STREAM = 0x1000000,
		INVALID_PARAM = 0x1010000,
	};

#include "oracle_parser.h"
#include "oracle_parser.cpp"
#include "oracle_dec.inc"
} // namespace oracle

bool oracle_sps_parse(uint8_t* data, uint32_t length, oracle_sps& out)
{
	oracle::h264State_seq_parameter_set_t sps{};
	if (!oracle::h264Parser_ParseSPS(data, length, sps))
		return false;
	out = {sps.profile_idc, sps.constraint, sps.level_idc, sps.chroma_format_idc, sps.separate_colour_plane_flag,
		   sps.bit_depth_luma_minus8, sps.bit_depth_chroma_minus8, sps.qpprime_y_zero_transform_bypass_flag,
		   sps.seq_scaling_matrix_present_flag, sps.log2_max_frame_num_minus4, sps.pic_order_cnt_type,
		   sps.log2_max_pic_order_cnt_lsb_minus4, sps.num_ref_frames, sps.gaps_in_frame_num_value_allowed_flag,
		   sps.pic_width_in_mbs_minus1, sps.pic_height_in_map_units_minus1, sps.frame_mbs_only_flag,
		   sps.mb_adaptive_frame_field_flag, sps.direct_8x8_inference_flag, sps.frame_cropping_flag,
		   sps.frame_crop_left_offset, sps.frame_crop_right_offset, sps.frame_crop_top_offset, sps.frame_crop_bottom_offset};
	return true;
}

bool oracle_image_size(uint8_t* data, uint32_t length, uint32_t* w, uint32_t* h, uint8_t* fmo)
{
	oracle::RBSPInputBitstream rbsp(data, length, false);
	oracle::H264Dec_SeqParameterSet ps;
	const bool r = oracle::H264Dec_parseSequencePS(rbsp, ps);
	*w = ps.pic_width_in_luma_samples;
	*h = ps.pic_height_in_map_units_x16;
	*fmo = ps.frame_mbs_only_flag;
	return r;
}

bool oracle_is_idr(uint8_t* data, uint32_t length)
{
	return oracle::IsIDRSlice(data, (sint32)length);
}

uint32_t oracle_decunit_length(uint8_t* data, uint32_t max_length, uint32_t offset, uint32_t* out)
{
	uint32be v = 0;
	const oracle::H264DEC_STATUS r = oracle::H264DECCheckDecunitLength(nullptr, data, max_length, offset, &v);
	*out = v;
	return (uint32_t)r;
}

// the NAL units the old splitter gave: their offsets and lengths, and what
// each read as bits
unsigned oracle_split(uint8_t* data, uint32_t length, bool must_end, unsigned max, oracle_unit* units)
{
	oracle::NALInputBitstream nal(data, length);
	unsigned n = 0;
	oracle::RBSPInputBitstream rbsp;
	while (n < max && nal.getNextRBSP(rbsp, must_end))
	{
		oracle_unit& u = units[n++];
		u.offset = (int32_t)(rbsp.getBasePtr() - data);
		u.length = rbsp.getBaseLength();
		// a run of reads of every kind, as a fingerprint
		u.hash = 2166136261u;
		for (int k = 0; k < 24; k++)
		{
			uint32_t v;
			switch (k % 4)
			{
			case 0: v = rbsp.readBit(); break;
			case 1: v = rbsp.readUV_E(); break;
			case 2: v = (uint32_t)rbsp.readSV_E(); break;
			default: v = rbsp.readBits(7); break;
			}
			u.hash = (u.hash ^ v) * 16777619u;
		}
		u.end = rbsp.isEndOfStream();
		if (nal.isEndOfStream())
			break;
	}
	return n;
}
