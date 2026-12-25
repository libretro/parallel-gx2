// Flat calls into the old H.264 reading (oracle_wrap.cpp) for h264_test.cpp
#pragma once

#include <cstdint>

struct oracle_sps
{
	uint8_t profile_idc, constraint, level_idc;
	uint32_t chroma_format_idc;
	uint8_t separate_colour_plane_flag;
	uint32_t bit_depth_luma_minus8, bit_depth_chroma_minus8;
	uint8_t qpprime_y_zero_transform_bypass_flag, seq_scaling_matrix_present_flag;
	uint32_t log2_max_frame_num_minus4, pic_order_cnt_type, log2_max_pic_order_cnt_lsb_minus4, num_ref_frames,
		gaps_in_frame_num_value_allowed_flag, pic_width_in_mbs_minus1, pic_height_in_map_units_minus1;
	uint8_t frame_mbs_only_flag, mb_adaptive_frame_field_flag, direct_8x8_inference_flag, frame_cropping_flag;
	uint32_t frame_crop_left_offset, frame_crop_right_offset, frame_crop_top_offset, frame_crop_bottom_offset;
};

struct oracle_unit
{
	int32_t offset, length;
	uint32_t hash;
	bool end;
};

bool oracle_sps_parse(uint8_t* data, uint32_t length, oracle_sps& out);
bool oracle_image_size(uint8_t* data, uint32_t length, uint32_t* w, uint32_t* h, uint8_t* fmo);
bool oracle_is_idr(uint8_t* data, uint32_t length);
uint32_t oracle_decunit_length(uint8_t* data, uint32_t max_length, uint32_t offset, uint32_t* out);
unsigned oracle_split(uint8_t* data, uint32_t length, bool must_end, unsigned max, oracle_unit* units);
