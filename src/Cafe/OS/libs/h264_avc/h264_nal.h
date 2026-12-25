#ifndef CEMU_H264_NAL_H
#define CEMU_H264_NAL_H

/* H.264 bitstream reading for the h264 library: a NAL unit stream split at
 * its start codes, an RBSP read a bit at a time (emulation prevention bytes
 * left out), and the sequence parameter set's geometry. Nothing reads past
 * the stream it is given. MSVC C89. */

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

typedef struct h264_rbsp
{
   const uint8_t *data;
   uint32_t length;
   uint32_t at;   /* the byte read */
   uint32_t bit;  /* the bit of it, from the top */
   uint8_t cur;   /* data[at], 0 past the end */
   bool remove_emulation;
} h264_rbsp_t;

void h264_rbsp_init(h264_rbsp_t *s, const uint8_t *data, uint32_t length,
      bool remove_emulation);
/* each 0 past the end */
unsigned h264_rbsp_bit(h264_rbsp_t *s);
uint32_t h264_rbsp_bits(h264_rbsp_t *s, unsigned count);
uint8_t h264_rbsp_u8(h264_rbsp_t *s);
uint32_t h264_rbsp_ue(h264_rbsp_t *s);
int32_t h264_rbsp_se(h264_rbsp_t *s);
/* the stop bit and its padding, ending the stream */
bool h264_rbsp_trailing(h264_rbsp_t *s);
bool h264_rbsp_end(const h264_rbsp_t *s);

typedef struct h264_nal
{
   const uint8_t *data;
   int32_t length;
   int32_t at;
} h264_nal_t;

void h264_nal_init(h264_nal_t *s, const uint8_t *data, uint32_t length);
/* the next NAL unit after its start code, to the next start code or, unless
 * must_end_at_start_code, the end of the stream */
bool h264_nal_next(h264_nal_t *s, h264_rbsp_t *rbsp, bool must_end_at_start_code);
bool h264_nal_end(const h264_nal_t *s);

/* what the decode engine reads of a sequence parameter set */
typedef struct h264_sps
{
   uint8_t profile_idc;
   uint8_t constraint;
   uint8_t level_idc;
   uint32_t chroma_format_idc;
   uint8_t separate_colour_plane_flag;
   uint32_t bit_depth_luma_minus8;
   uint32_t bit_depth_chroma_minus8;
   uint8_t qpprime_y_zero_transform_bypass_flag;
   uint8_t seq_scaling_matrix_present_flag;
   uint32_t log2_max_frame_num_minus4;
   uint32_t pic_order_cnt_type;
   uint32_t log2_max_pic_order_cnt_lsb_minus4;
   uint32_t num_ref_frames;
   uint32_t gaps_in_frame_num_value_allowed_flag;
   uint32_t pic_width_in_mbs_minus1;
   uint32_t pic_height_in_map_units_minus1;
   uint8_t frame_mbs_only_flag;
   uint8_t mb_adaptive_frame_field_flag;
   uint8_t direct_8x8_inference_flag;
   uint8_t frame_cropping_flag;
   uint32_t frame_crop_left_offset;
   uint32_t frame_crop_right_offset;
   uint32_t frame_crop_top_offset;
   uint32_t frame_crop_bottom_offset;
} h264_sps_t;

/* An SPS's RBSP after its NAL header byte; false unless it ends in its
 * trailing bits */
bool h264_sps_parse(const uint8_t *data, uint32_t length, h264_sps_t *sps);

/* H264DECGetImageSize's reading of an SPS: baseline, main or high 4:2:0
 * only, its fields in their ranges; the width and height in luma samples of
 * a frame or field pair (map units x 16) */
bool h264_sps_image_size(h264_rbsp_t *s, uint32_t *width,
      uint32_t *height_map_units_x16, uint8_t *frame_mbs_only);

/* the first picture slice's type (an IDR or not) in a stream */
bool h264_is_idr(const uint8_t *data, uint32_t length);

enum
{
   H264_UNIT_OK = 0,
   H264_UNIT_INVALID_PARAM,
   H264_UNIT_BAD_STREAM
};
/* H264DECCheckDecunitLength: the bytes from data + offset through the end
 * of the first picture slice */
int h264_decunit_length(const uint8_t *data, uint32_t max_length,
      uint32_t offset, uint32_t *unit_length);

RETRO_END_DECLS

#endif
