/* The Xbox 360 Skylander portal's framing (sky_x360.h). C89. */

#include <string.h>

#include "sky_x360.h"

static const uint8_t s_data_header[SKY_X360_HEADER] = { 0x0B, 0x14 };
static const uint8_t s_audio_header[SKY_X360_HEADER] = { 0x0B, 0x17 };

size_t sky_x360_frame_data(const uint8_t *data, size_t len, uint8_t *out, size_t cap)
{
   if (cap < SKY_X360_HEADER || len > cap - SKY_X360_HEADER)
      return 0;
   memcpy(out, s_data_header, SKY_X360_HEADER);
   if (len)
      memcpy(out + SKY_X360_HEADER, data, len);
   return SKY_X360_HEADER + len;
}

size_t sky_x360_frame_audio(struct g72x_state *state, const uint8_t *pcm, size_t len, uint8_t *out, size_t cap)
{
   const size_t pairs = len / 4;
   size_t i;
   if (cap < SKY_X360_HEADER || pairs > cap - SKY_X360_HEADER)
      return 0;
   memcpy(out, s_audio_header, SKY_X360_HEADER);
   for (i = 0; i < pairs; i++)
   {
      const uint8_t *p = pcm + i * 4;
      const int a = (int16_t)(uint16_t)(p[0] | (p[1] << 8));
      const int b = (int16_t)(uint16_t)(p[2] | (p[3] << 8));
      const int ca = g721_encoder(a, state) & 0x0F;
      const int cb = g721_encoder(b, state) & 0x0F;
      out[SKY_X360_HEADER + i] = (uint8_t)((cb << 4) | ca);
   }
   return SKY_X360_HEADER + pairs;
}
