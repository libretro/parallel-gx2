/* H.264 bitstream reading, as Cemu's H264Parser read it, but within the
 * stream given: the old reader looked at the byte past the end on every
 * step to it, and its start code skip at a three-byte tail, which could
 * take it past the next start code into an assert that stops the process.
 *
 * The SPS parse reads what the spec has where the old one did not: the
 * fields of picture order count type 1 (which it left in the stream, so
 * that the geometry after them was read from the wrong bits), a VUI's
 * overscan_appropriate_flag (which made an SPS with overscan info fail its
 * trailing bits), and the 4:4:4 scaling lists (where it stopped the process
 * on an assert). An HRD of more than the spec's 32 CPBs is refused where
 * the old loop's 8-bit counter never ended. */

#include <string.h>

#include "Cafe/OS/libs/h264_avc/h264_nal.h"

/* ---- RBSP */

static uint8_t rbsp_byte(const h264_rbsp_t *s, uint32_t at)
{
   return at < s->length ? s->data[at] : 0;
}

void h264_rbsp_init(h264_rbsp_t *s, const uint8_t *data, uint32_t length,
      bool remove_emulation)
{
   s->data = data;
   s->length = length;
   s->at = 0;
   s->bit = 0;
   s->remove_emulation = remove_emulation;
   s->cur = rbsp_byte(s, 0);
}

/* to the next byte, over an emulation prevention byte (00 00 03) */
static void rbsp_next_byte(h264_rbsp_t *s)
{
   s->at++;
   if (s->remove_emulation && s->at >= 2 && s->at < s->length
         && s->data[s->at - 2] == 0 && s->data[s->at - 1] == 0
         && s->data[s->at] == 3)
      s->at++;
   s->cur = rbsp_byte(s, s->at);
}

bool h264_rbsp_end(const h264_rbsp_t *s)
{
   return s->at >= s->length;
}

unsigned h264_rbsp_bit(h264_rbsp_t *s)
{
   unsigned v;
   if (s->at >= s->length)
      return 0;
   v = (s->cur >> (7 - s->bit)) & 1;
   if (++s->bit >= 8)
   {
      s->bit = 0;
      rbsp_next_byte(s);
   }
   return v;
}

uint32_t h264_rbsp_bits(h264_rbsp_t *s, unsigned count)
{
   uint32_t v = 0;
   unsigned i;
   for (i = 0; i < count; i++)
      v = (v << 1) | h264_rbsp_bit(s);
   return v;
}

/* a byte at a byte boundary */
uint8_t h264_rbsp_u8(h264_rbsp_t *s)
{
   uint8_t v;
   if (s->at >= s->length)
      return 0;
   v = s->cur;
   rbsp_next_byte(s);
   return v;
}

/* Exp-Golomb; 0 for more than 30 leading zeros */
uint32_t h264_rbsp_ue(h264_rbsp_t *s)
{
   unsigned i;
   if (h264_rbsp_bit(s))
      return 0;
   for (i = 1; i < 31; i++)
      if (h264_rbsp_bit(s))
         return ((1u << i) - 1) + h264_rbsp_bits(s, i);
   return 0;
}

int32_t h264_rbsp_se(h264_rbsp_t *s)
{
   const uint32_t t = h264_rbsp_ue(s);
   if (t == 0)
      return 0;
   if (t & 1)
      return (int32_t)((t + 1) / 2);
   return -(int32_t)((t + 1) / 2);
}

bool h264_rbsp_trailing(h264_rbsp_t *s)
{
   if (h264_rbsp_bit(s) == 0)
      return false;
   while (s->bit != 0)
      if (h264_rbsp_bit(s) != 0)
         return false;
   return s->at >= s->length;
}

/* ---- NAL units */

void h264_nal_init(h264_nal_t *s, const uint8_t *data, uint32_t length)
{
   s->data = data;
   s->length = (int32_t)length;
   s->at = 0;
}

bool h264_nal_end(const h264_nal_t *s)
{
   return s->at >= s->length;
}

static int nal_start3(const h264_nal_t *s, int32_t at)
{
   return at + 3 <= s->length && s->data[at] == 0 && s->data[at + 1] == 0
      && s->data[at + 2] == 1;
}

static int nal_start4(const h264_nal_t *s, int32_t at)
{
   return at + 4 <= s->length && s->data[at] == 0 && s->data[at + 1] == 0
      && s->data[at + 2] == 0 && s->data[at + 3] == 1;
}

/* the next start code after the one at the read position, if any; one in
 * the last three bytes is not looked for, as it was not */
static int32_t nal_find_next(const h264_nal_t *s)
{
   int32_t o = s->at;
   if (o >= s->length)
      return -1;
   if (nal_start3(s, o))
      o += 3;
   else if (nal_start4(s, o))
      o += 4;
   while (o < s->length - 3)
   {
      if (s->data[o] == 0 && s->data[o + 1] == 0
            && (s->data[o + 2] == 1 || nal_start4(s, o)))
         return o;
      o++;
   }
   return -1;
}

bool h264_nal_next(h264_nal_t *s, h264_rbsp_t *rbsp, bool must_end_at_start_code)
{
   int32_t next = nal_find_next(s);
   if (next < 0)
   {
      if (must_end_at_start_code)
         return false;
      next = s->length;
   }
   if (next <= s->at)
      return false;
   if (nal_start3(s, s->at))
      s->at += 3;
   else if (nal_start4(s, s->at))
      s->at += 4;
   if (s->at > next) /* a start code running into the next: none */
      s->at = next;
   h264_rbsp_init(rbsp, s->data + s->at, (uint32_t)(next - s->at), true);
   s->at = next;
   return true;
}

/* ---- the SPS */

static void skip_scaling_list(h264_rbsp_t *s, unsigned size)
{
   int32_t last = 8, next = 8;
   unsigned i;
   for (i = 0; i < size; i++)
   {
      if (next != 0)
         next = (last + h264_rbsp_se(s) + 256) % 256;
      if (next != 0)
         last = next;
   }
}

/* returns false for more CPBs than the spec allows */
static bool skip_hrd(h264_rbsp_t *s)
{
   const uint32_t cpb_cnt_minus1 = h264_rbsp_ue(s);
   uint32_t i;
   if (cpb_cnt_minus1 > 31)
      return false;
   h264_rbsp_bits(s, 8); /* bit_rate_scale, cpb_size_scale */
   for (i = 0; i <= cpb_cnt_minus1; i++)
   {
      h264_rbsp_ue(s); /* bit_rate_value_minus1 */
      h264_rbsp_ue(s); /* cpb_size_value_minus1 */
      h264_rbsp_bit(s); /* cbr_flag */
   }
   h264_rbsp_bits(s, 20); /* the four delay and offset lengths */
   return true;
}

static bool skip_vui(h264_rbsp_t *s)
{
   unsigned nal_hrd, vcl_hrd;
   if (h264_rbsp_bit(s)) /* aspect_ratio_info_present_flag */
   {
      if (h264_rbsp_bits(s, 8) == 255) /* Extended_SAR */
         h264_rbsp_bits(s, 32);
   }
   if (h264_rbsp_bit(s)) /* overscan_info_present_flag */
      h264_rbsp_bit(s); /* overscan_appropriate_flag */
   if (h264_rbsp_bit(s)) /* video_signal_type_present_flag */
   {
      h264_rbsp_bits(s, 4); /* video_format, video_full_range_flag */
      if (h264_rbsp_bit(s)) /* colour_description_present_flag */
         h264_rbsp_bits(s, 24);
   }
   if (h264_rbsp_bit(s)) /* chroma_loc_info_present_flag */
   {
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
   }
   if (h264_rbsp_bit(s)) /* timing_info_present_flag */
   {
      h264_rbsp_bits(s, 32);
      h264_rbsp_bits(s, 32);
      h264_rbsp_bit(s);
   }
   nal_hrd = h264_rbsp_bit(s);
   if (nal_hrd && !skip_hrd(s))
      return false;
   vcl_hrd = h264_rbsp_bit(s);
   if (vcl_hrd && !skip_hrd(s))
      return false;
   if (nal_hrd || vcl_hrd)
      h264_rbsp_bit(s); /* low_delay_hrd_flag */
   h264_rbsp_bit(s); /* pic_struct_present_flag */
   if (h264_rbsp_bit(s)) /* bitstream_restriction_flag */
   {
      h264_rbsp_bit(s);
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
   }
   return true;
}

static bool high_profile(uint8_t p)
{
   return p == 100 || p == 110 || p == 122 || p == 244 || p == 44 || p == 83
      || p == 86 || p == 118 || p == 128 || p == 138 || p == 139 || p == 134
      || p == 135;
}

bool h264_sps_parse(const uint8_t *data, uint32_t length, h264_sps_t *sps)
{
   h264_rbsp_t st;
   h264_rbsp_t *s = &st;
   unsigned i;
   h264_rbsp_init(s, data, length, true);
   memset(sps, 0, sizeof(*sps));
   sps->profile_idc = h264_rbsp_u8(s);
   sps->constraint = h264_rbsp_u8(s);
   sps->level_idc = h264_rbsp_u8(s);
   sps->chroma_format_idc = 1; /* 7.4.2.1.1 */
   h264_rbsp_ue(s); /* seq_parameter_set_id */
   if (high_profile(sps->profile_idc))
   {
      sps->chroma_format_idc = h264_rbsp_ue(s);
      if (sps->chroma_format_idc == 3)
         sps->separate_colour_plane_flag = (uint8_t)h264_rbsp_bit(s);
      sps->bit_depth_luma_minus8 = h264_rbsp_ue(s);
      sps->bit_depth_chroma_minus8 = h264_rbsp_ue(s);
      sps->qpprime_y_zero_transform_bypass_flag = (uint8_t)h264_rbsp_bit(s);
      sps->seq_scaling_matrix_present_flag = (uint8_t)h264_rbsp_bit(s);
      if (sps->seq_scaling_matrix_present_flag)
      {
         /* six 4x4 lists, then two 8x8, or six for 4:4:4 */
         const unsigned lists = sps->chroma_format_idc == 3 ? 12 : 8;
         for (i = 0; i < lists; i++)
            if (h264_rbsp_bit(s))
               skip_scaling_list(s, i < 6 ? 16 : 64);
      }
   }
   sps->log2_max_frame_num_minus4 = h264_rbsp_ue(s);
   sps->pic_order_cnt_type = h264_rbsp_ue(s);
   if (sps->pic_order_cnt_type == 0)
      sps->log2_max_pic_order_cnt_lsb_minus4 = h264_rbsp_ue(s);
   else if (sps->pic_order_cnt_type == 1)
   {
      uint32_t cycle;
      h264_rbsp_bit(s); /* delta_pic_order_always_zero_flag */
      h264_rbsp_se(s); /* offset_for_non_ref_pic */
      h264_rbsp_se(s); /* offset_for_top_to_bottom_field */
      cycle = h264_rbsp_ue(s);
      if (cycle > 255)
         return false;
      for (i = 0; i < cycle; i++)
         h264_rbsp_se(s);
   }
   sps->num_ref_frames = h264_rbsp_ue(s);
   sps->gaps_in_frame_num_value_allowed_flag = h264_rbsp_bit(s);
   sps->pic_width_in_mbs_minus1 = h264_rbsp_ue(s);
   sps->pic_height_in_map_units_minus1 = h264_rbsp_ue(s);
   sps->frame_mbs_only_flag = (uint8_t)h264_rbsp_bit(s);
   if (!sps->frame_mbs_only_flag)
      sps->mb_adaptive_frame_field_flag = (uint8_t)h264_rbsp_bit(s);
   sps->direct_8x8_inference_flag = (uint8_t)h264_rbsp_bit(s);
   sps->frame_cropping_flag = (uint8_t)h264_rbsp_bit(s);
   if (sps->frame_cropping_flag)
   {
      sps->frame_crop_left_offset = h264_rbsp_ue(s);
      sps->frame_crop_right_offset = h264_rbsp_ue(s);
      sps->frame_crop_top_offset = h264_rbsp_ue(s);
      sps->frame_crop_bottom_offset = h264_rbsp_ue(s);
   }
   if (h264_rbsp_bit(s) && !skip_vui(s)) /* vui_parameters_present_flag */
      return false;
   return h264_rbsp_trailing(s);
}

bool h264_sps_image_size(h264_rbsp_t *s, uint32_t *width,
      uint32_t *height_map_units_x16, uint8_t *frame_mbs_only)
{
   uint32_t profile, v, w, h, i;
   *width = 0;
   *height_map_units_x16 = 0;
   *frame_mbs_only = 0;
   profile = h264_rbsp_bits(s, 8);
   if (profile != 66 && profile != 77 && profile != 100)
      return false;
   h264_rbsp_bits(s, 16); /* constraint_set flags, level_idc */
   if (h264_rbsp_ue(s) >= 32) /* seq_parameter_set_id */
      return false;
   if (profile == 100)
   {
      if (h264_rbsp_ue(s) > 1) /* chroma_format_idc */
         return false;
      h264_rbsp_ue(s); /* bit depths */
      h264_rbsp_ue(s);
      h264_rbsp_bit(s); /* qpprime_y_zero_transform_bypass_flag */
      if (h264_rbsp_bit(s)) /* seq_scaling_matrix_present_flag */
         for (i = 0; i < 8; i++)
            if (h264_rbsp_bit(s))
               skip_scaling_list(s, i < 6 ? 16 : 64);
   }
   if (h264_rbsp_ue(s) > 12) /* log2_max_frame_num_minus4 */
      return false;
   v = h264_rbsp_ue(s); /* pic_order_cnt_type */
   if (v > 2)
      return false;
   if (v == 0)
   {
      if (h264_rbsp_ue(s) > 12)
         return false;
   }
   else if (v == 1)
   {
      uint32_t cycle;
      h264_rbsp_bit(s);
      h264_rbsp_se(s);
      h264_rbsp_se(s);
      cycle = h264_rbsp_ue(s);
      if (cycle > 0xFF)
         return false;
      for (i = 0; i < cycle; i++)
         h264_rbsp_se(s);
   }
   if (h264_rbsp_ue(s) > 16) /* max_num_ref_frames */
      return false;
   h264_rbsp_bit(s); /* gaps_in_frame_num_value_allowed_flag */
   w = 16 * (h264_rbsp_ue(s) + 1);
   if ((w & 0xFFF0) < 0x10)
      return false;
   h = 16 * (h264_rbsp_ue(s) + 1);
   if ((h & 0xFFF0) < 0x10)
      return false;
   *width = w;
   *height_map_units_x16 = h;
   *frame_mbs_only = (uint8_t)h264_rbsp_bit(s);
   if (!*frame_mbs_only)
      h264_rbsp_bit(s); /* mb_adaptive_frame_field_flag */
   h264_rbsp_bit(s); /* direct_8x8_inference_flag */
   if (h264_rbsp_bit(s)) /* frame_cropping_flag */
   {
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
      h264_rbsp_ue(s);
   }
   h264_rbsp_bit(s); /* vui_parameters_present_flag: the VUI is not needed */
   return true;
}

/* ---- the decoder's scans */

bool h264_is_idr(const uint8_t *data, uint32_t length)
{
   h264_nal_t nal;
   h264_rbsp_t rbsp;
   h264_nal_init(&nal, data, length);
   while (h264_nal_next(&nal, &rbsp, false))
   {
      const uint8_t header = h264_rbsp_u8(&rbsp);
      if (header & 0x80) /* corrupt */
         return false;
      if ((header & 0x1F) == 1) /* a slice, not IDR */
         return false;
      if ((header & 0x1F) == 5)
         return true;
   }
   return false;
}

int h264_decunit_length(const uint8_t *data, uint32_t max_length,
      uint32_t offset, uint32_t *unit_length)
{
   h264_nal_t nal;
   h264_rbsp_t rbsp;
   int32_t start = 0;
   bool found = false;
   if (offset >= max_length || max_length < 4)
      return H264_UNIT_INVALID_PARAM;
   data += offset;
   max_length -= offset;
   h264_nal_init(&nal, data, max_length);
   while (start < (int32_t)(max_length - 3))
   {
      if (data[start] == 0 && data[start + 1] == 0 && data[start + 2] == 1)
      {
         found = true;
         break;
      }
      start++;
   }
   if (!found)
      return H264_UNIT_BAD_STREAM;
   /* the NAL scan goes on from the stream's start, as it did; only the
    * length is counted from the start code */
   data += start;
   while (!h264_nal_end(&nal) && h264_nal_next(&nal, &rbsp, true))
   {
      const uint8_t header = h264_rbsp_u8(&rbsp);
      const uint8_t type = header & 0x1F;
      if (header & 0x80)
         continue;
      if (type == 1 || type == 5)
      {
         *unit_length = (uint32_t)((rbsp.data + rbsp.length) - data)
            + (uint32_t)start;
         return H264_UNIT_OK;
      }
   }
   return H264_UNIT_BAD_STREAM;
}
