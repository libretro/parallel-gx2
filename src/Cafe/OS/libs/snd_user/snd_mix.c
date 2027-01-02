/* snd_user's MIX library in C89 (snd_mix.h) */

#include <string.h>
#include <retro_inline.h>

#include "snd_mix.h"

#define MODE_PREFADER 0x7u        /* the aux buses taken before the fader */
#define MODE_MUTE     0x8u        /* the input level muted */
#define MODE_INPUT    0x10000000u /* the input level to take */
#define MODE_VE       0x20000000u /* the envelope to land */
#define MODE_VOLUME   0x40000000u /* the device's volumes to work out */
#define MODE_APPLY    0x80000000u /* the device's volumes to land */

static const uint16_t s_volume[0x388 + 0x3C + 1] =
{
   /* (uint16)(0x8000 * pow(10.0,(i - 0x388) / 200.0)) */
   0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
   2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
   5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9, 9, 0xA, 0xA, 0xA, 0xA, 0xA, 0xA, 0xA, 0xA, 0xA, 0xB, 0xB, 0xB, 0xB, 0xB, 0xB, 0xB, 0xC,
   0xC, 0xC, 0xC, 0xC, 0xC, 0xC, 0xD, 0xD, 0xD, 0xD, 0xD, 0xD, 0xD, 0xE, 0xE, 0xE, 0xE, 0xE, 0xE, 0xF, 0xF, 0xF, 0xF, 0xF, 0x10, 0x10, 0x10, 0x10, 0x10, 0x11, 0x11, 0x11, 0x11, 0x11, 0x12, 0x12, 0x12, 0x12, 0x12, 0x13, 0x13, 0x13,
   0x13, 0x13, 0x14, 0x14, 0x14, 0x14, 0x15, 0x15, 0x15, 0x15, 0x16, 0x16, 0x16, 0x16, 0x17, 0x17, 0x17, 0x18, 0x18, 0x18, 0x18, 0x19, 0x19, 0x19, 0x1A, 0x1A, 0x1A, 0x1A, 0x1B, 0x1B, 0x1B, 0x1C, 0x1C, 0x1C, 0x1D, 0x1D, 0x1D, 0x1E,
   0x1E, 0x1E, 0x1F, 0x1F, 0x20, 0x20, 0x20, 0x21, 0x21, 0x21, 0x22, 0x22, 0x23, 0x23, 0x23, 0x24, 0x24, 0x25, 0x25, 0x26, 0x26, 0x26, 0x27, 0x27, 0x28, 0x28, 0x29, 0x29, 0x2A, 0x2A, 0x2B, 0x2B, 0x2C, 0x2C, 0x2D, 0x2D, 0x2E, 0x2E,
   0x2F, 0x2F, 0x30, 0x31, 0x31, 0x32, 0x32, 0x33, 0x33, 0x34, 0x35, 0x35, 0x36, 0x37, 0x37, 0x38, 0x38, 0x39, 0x3A, 0x3A, 0x3B, 0x3C, 0x3D, 0x3D, 0x3E, 0x3F, 0x3F, 0x40, 0x41, 0x42, 0x42, 0x43, 0x44, 0x45, 0x46, 0x46, 0x47, 0x48,
   0x49, 0x4A, 0x4B, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61, 0x62, 0x64, 0x65, 0x66, 0x67, 0x68, 0x6A, 0x6B, 0x6C, 0x6D, 0x6F, 0x70,
   0x71, 0x72, 0x74, 0x75, 0x76, 0x78, 0x79, 0x7B, 0x7C, 0x7E, 0x7F, 0x80, 0x82, 0x83, 0x85, 0x87, 0x88, 0x8A, 0x8B, 0x8D, 0x8F, 0x90, 0x92, 0x94, 0x95, 0x97, 0x99, 0x9B, 0x9C, 0x9E, 0xA0, 0xA2, 0xA4, 0xA6, 0xA8, 0xAA, 0xAB, 0xAD,
   0xAF, 0xB2, 0xB4, 0xB6, 0xB8, 0xBA, 0xBC, 0xBE, 0xC0, 0xC3, 0xC5, 0xC7, 0xCA, 0xCC, 0xCE, 0xD1, 0xD3, 0xD6, 0xD8, 0xDB, 0xDD, 0xE0, 0xE2, 0xE5, 0xE7, 0xEA, 0xED, 0xF0, 0xF2, 0xF5, 0xF8, 0xFB, 0xFE, 0x101, 0x104, 0x107, 0x10A, 0x10D,
   0x110, 0x113, 0x116, 0x11A, 0x11D, 0x120, 0x124, 0x127, 0x12A, 0x12E, 0x131, 0x135, 0x138, 0x13C, 0x140, 0x143, 0x147, 0x14B, 0x14F, 0x153, 0x157, 0x15B, 0x15F, 0x163, 0x167, 0x16B, 0x16F, 0x173, 0x178, 0x17C, 0x180, 0x185, 0x189,
   0x18E, 0x193, 0x197, 0x19C, 0x1A1, 0x1A6, 0x1AB, 0x1AF, 0x1B4, 0x1BA, 0x1BF, 0x1C4, 0x1C9, 0x1CE, 0x1D4, 0x1D9, 0x1DF, 0x1E4, 0x1EA, 0x1EF, 0x1F5, 0x1FB, 0x201, 0x207, 0x20D, 0x213, 0x219, 0x21F, 0x226, 0x22C, 0x232, 0x239, 0x240,
   0x246, 0x24D, 0x254, 0x25B, 0x262, 0x269, 0x270, 0x277, 0x27E, 0x286, 0x28D, 0x295, 0x29D, 0x2A4, 0x2AC, 0x2B4, 0x2BC, 0x2C4, 0x2CC, 0x2D5, 0x2DD, 0x2E6, 0x2EE, 0x2F7, 0x300, 0x309, 0x312, 0x31B, 0x324, 0x32D, 0x337, 0x340, 0x34A,
   0x354, 0x35D, 0x367, 0x371, 0x37C, 0x386, 0x390, 0x39B, 0x3A6, 0x3B1, 0x3BB, 0x3C7, 0x3D2, 0x3DD, 0x3E9, 0x3F4, 0x400, 0x40C, 0x418, 0x424, 0x430, 0x43D, 0x449, 0x456, 0x463, 0x470, 0x47D, 0x48A, 0x498, 0x4A5, 0x4B3, 0x4C1, 0x4CF,
   0x4DD, 0x4EC, 0x4FA, 0x509, 0x518, 0x527, 0x536, 0x546, 0x555, 0x565, 0x575, 0x586, 0x596, 0x5A6, 0x5B7, 0x5C8, 0x5D9, 0x5EB, 0x5FC, 0x60E, 0x620, 0x632, 0x644, 0x657, 0x66A, 0x67D, 0x690, 0x6A4, 0x6B7, 0x6CB, 0x6DF, 0x6F4, 0x708,
   0x71D, 0x732, 0x748, 0x75D, 0x773, 0x789, 0x79F, 0x7B6, 0x7CD, 0x7E4, 0x7FB, 0x813, 0x82B, 0x843, 0x85C, 0x874, 0x88E, 0x8A7, 0x8C1, 0x8DA, 0x8F5, 0x90F, 0x92A, 0x945, 0x961, 0x97D, 0x999, 0x9B5, 0x9D2, 0x9EF, 0xA0D, 0xA2A, 0xA48,
   0xA67, 0xA86, 0xAA5, 0xAC5, 0xAE5, 0xB05, 0xB25, 0xB47, 0xB68, 0xB8A, 0xBAC, 0xBCF, 0xBF2, 0xC15, 0xC39, 0xC5D, 0xC82, 0xCA7, 0xCCC, 0xCF2, 0xD19, 0xD3F, 0xD67, 0xD8E, 0xDB7, 0xDDF, 0xE08, 0xE32, 0xE5C, 0xE87, 0xEB2, 0xEDD, 0xF09,
   0xF36, 0xF63, 0xF91, 0xFBF, 0xFEE, 0x101D, 0x104D, 0x107D, 0x10AE, 0x10DF, 0x1111, 0x1144, 0x1177, 0x11AB, 0x11DF, 0x1214, 0x124A, 0x1280, 0x12B7, 0x12EE, 0x1326, 0x135F, 0x1399, 0x13D3, 0x140D, 0x1449, 0x1485, 0x14C2, 0x14FF, 0x153E,
   0x157D, 0x15BC, 0x15FD, 0x163E, 0x1680, 0x16C3, 0x1706, 0x174A, 0x178F, 0x17D5, 0x181C, 0x1863, 0x18AC, 0x18F5, 0x193F, 0x198A, 0x19D5, 0x1A22, 0x1A6F, 0x1ABE, 0x1B0D, 0x1B5D, 0x1BAE, 0x1C00, 0x1C53, 0x1CA7, 0x1CFC, 0x1D52, 0x1DA9,
   0x1E01, 0x1E5A, 0x1EB4, 0x1F0F, 0x1F6B, 0x1FC8, 0x2026, 0x2086, 0x20E6, 0x2148, 0x21AA, 0x220E, 0x2273, 0x22D9, 0x2341, 0x23A9, 0x2413, 0x247E, 0x24EA, 0x2557, 0x25C6, 0x2636, 0x26A7, 0x271A, 0x278E, 0x2803, 0x287A, 0x28F2, 0x296B,
   0x29E6, 0x2A62, 0x2AE0, 0x2B5F, 0x2BDF, 0x2C61, 0x2CE5, 0x2D6A, 0x2DF1, 0x2E79, 0x2F03, 0x2F8E, 0x301B, 0x30AA, 0x313A, 0x31CC, 0x325F, 0x32F5, 0x338C, 0x3425, 0x34BF, 0x355B, 0x35FA, 0x369A, 0x373C, 0x37DF, 0x3885, 0x392C, 0x39D6,
   0x3A81, 0x3B2F, 0x3BDE, 0x3C90, 0x3D43, 0x3DF9, 0x3EB1, 0x3F6A, 0x4026, 0x40E5, 0x41A5, 0x4268, 0x432C, 0x43F4, 0x44BD, 0x4589, 0x4657, 0x4727, 0x47FA, 0x48D0, 0x49A8, 0x4A82, 0x4B5F, 0x4C3E, 0x4D20, 0x4E05, 0x4EEC, 0x4FD6, 0x50C3,
   0x51B2, 0x52A4, 0x5399, 0x5491, 0x558C, 0x5689, 0x578A, 0x588D, 0x5994, 0x5A9D, 0x5BAA, 0x5CBA, 0x5DCD, 0x5EE3, 0x5FFC, 0x6119, 0x6238, 0x635C, 0x6482, 0x65AC, 0x66D9, 0x680A, 0x693F, 0x6A77, 0x6BB2, 0x6CF2, 0x6E35, 0x6F7B, 0x70C6,
   0x7214, 0x7366, 0x74BC, 0x7616, 0x7774, 0x78D6, 0x7A3D, 0x7BA7, 0x7D16, 0x7E88, 0x7FFF, 0x817B, 0x82FB, 0x847F, 0x8608, 0x8795, 0x8927, 0x8ABE, 0x8C59, 0x8DF9, 0x8F9E, 0x9148, 0x92F6, 0x94AA, 0x9663, 0x9820, 0x99E3, 0x9BAB, 0x9D79,
   0x9F4C, 0xA124, 0xA302, 0xA4E5, 0xA6CE, 0xA8BC, 0xAAB0, 0xACAA, 0xAEAA, 0xB0B0, 0xB2BC, 0xB4CE, 0xB6E5, 0xB904, 0xBB28, 0xBD53, 0xBF84, 0xC1BC, 0xC3FA, 0xC63F, 0xC88B, 0xCADD, 0xCD37, 0xCF97, 0xD1FE, 0xD46D, 0xD6E3, 0xD960, 0xDBE4,
   0xDE70, 0xE103, 0xE39E, 0xE641, 0xE8EB, 0xEB9E, 0xEE58, 0xF11B, 0xF3E6, 0xF6B9, 0xF994, 0xFC78, 0xFF64
};
static const int16_t s_pan[128] =
{
   /* round(100 * log10((127 - index) / 127.0)) */
   0, 0,
   -1, -1, -1, -2, -2, -2, -3, -3, -4, -4, -4, -5, -5, -5,
   -6, -6, -7, -7, -7, -8, -8, -9, -9, -10, -10, -10, -11, -11,
   -12, -12, -13, -13, -14, -14, -14, -15, -15, -16, -16, -17, -17, -18,
   -18, -19, -20, -20, -21, -21, -22, -22, -23, -23, -24, -25, -25, -26,
   -26, -27, -28, -28, -29, -30, -30, -31, -32, -33, -33, -34, -35, -36,
   -36, -37, -38, -39, -40, -40, -41, -42, -43, -44, -45, -46, -47, -48,
   -49, -50, -51, -52, -54, -55, -56, -57, -59, -60, -61, -63, -64, -66,
   -67, -69, -71, -72, -74, -76, -78, -80, -83, -85, -87, -90, -93, -96,
   -99, -102, -106, -110, -115, -120, -126, -133, -140, -150, -163, -180, -210, -904
};
static const int16_t s_pan_low[128] =
{
   /* (200.0 * log10(cos((i * M_PI) / 254.0))) */
   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -2, -2, -2, -2, -3, -3, -3, -4, -4, -4, -5, -5, -6, -6, -6, -7, -7, -8, -8,
   -9, -9, -10, -11, -11, -12, -12, -13, -14, -14, -15, -16, -17, -17, -18, -19, -20, -21, -21, -22, -23, -24, -25, -26, -27, -28, -29, -30, -31,
   -32, -34, -35, -36, -37, -38, -40, -41, -42, -44, -45, -47, -48, -50, -52, -53, -55, -57, -58, -60, -62, -64, -66, -68, -70, -73, -75, -77, -80,
   -82, -85, -88, -90, -93, -96, -100, -103, -106, -110, -114, -118, -122, -126, -131, -136, -141, -146, -152, -159, -166, -173, -181, -190, -201, -212, -225, -241, -261,
   -286, -321, -381, -960
};
static const int16_t s_pan_high[128] =
{
   /* (sint16)(200.0 * log10(sin((M_PI / 4.0) + (((double)i - 63.5) * M_PI / 730.0)))) */
   -61, -61, -60, -59, -59, -58, -58, -57, -56, -56, -55, -55, -54, -53, -53, -52, -52, -51, -50, -50, -49, -49, -48, -48, -47, -47, -46, -46, -45,
   -45, -44, -44, -43, -43, -42, -42, -41, -41, -40, -40, -39, -39, -38, -38, -38, -37, -37, -36, -36, -35, -35, -35, -34, -34, -33, -33, -32, -32,
   -32, -31, -31, -31, -30, -30, -29, -29, -29, -28, -28, -28, -27, -27, -27, -26, -26, -26, -25, -25, -25, -24, -24, -24, -23, -23, -23, -22, -22,
   -22, -21, -21, -21, -20, -20, -20, -20, -19, -19, -19, -18, -18, -18, -18, -17, -17, -17, -17, -16, -16, -16, -16, -15, -15, -15, -15, -14, -14,
   -14, -14, -13, -13, -13, -13, -13, -12, -12, -12, -12, -11
};

static mix_state_t s_mix;

mix_state_t *mix_state(void)
{
   return &s_mix;
}

uint32_t mix_translate(int32_t db)
{
   if (db <= -904)
      return 0;
   if (db >= 0x3C)
      return 0xFF64;
   return s_volume[db + 904];
}

static void reset_ctl(mix_ctl_t *c, int16_t lfe)
{
   c->pan    = 0x40;
   c->span   = 0x7F;
   c->fader  = 0;
   c->lfe    = lfe;
   c->aux[0] = c->aux[1] = c->aux[2] = -960;
}

void mix_reset_tv(mix_channel_t *ch)
{
   /* the TV's LFE is left as it is */
   ch->tv_mode = 0;
   reset_ctl(&ch->tv_control, ch->tv_control.lfe);
   memset(ch->tv_volume, 0, sizeof(ch->tv_volume));
}

void mix_reset_drc(mix_channel_t *ch, int index)
{
   ch->drc_mode[index] = 0;
   reset_ctl(&ch->drc_control[index], -960);
   memset(ch->drc_volume[index], 0, sizeof(ch->drc_volume[index]));
}

void mix_reset_rmt(mix_channel_t *ch, int index)
{
   ch->rmt_mode[index] = 0;
   reset_ctl(&ch->rmt_control[index], -960);
   memset(ch->rmt_volume[index], 0, sizeof(ch->rmt_volume[index]));
}

void mix_reset(mix_channel_t *ch)
{
   int i;
   ch->update_mode   = MODE_INPUT | MODE_VOLUME;
   ch->input_level   = 0;
   ch->volume.volume = 0;
   ch->volume.target = 0;
   mix_reset_tv(ch);
   for (i = 0; i < 2; i++)
      mix_reset_drc(ch, i);
   for (i = 0; i < 4; i++)
      mix_reset_rmt(ch, i);
}

static INLINE uint32_t clamp127(int32_t v)
{
   return v < 0 ? 0 : v > 0x7F ? 0x7F : (uint32_t)v;
}

void mix_pan(const mix_ctl_t *c, int device, int16_t *ch)
{
   /* a pan or span past the tables' 0 to 127 is their end */
   uint32_t pan   = clamp127(c->pan);
   uint32_t span  = clamp127(c->span);
   uint32_t pand  = 0x7F - pan;
   uint32_t spand = 0x7F - span;
   if (device != MIX_DEV_TV)
      return;
   if (s_mix.tv_sound == MIX_DPL2)
   {
      ch[0] = s_pan_low[pan];
      ch[1] = s_pan_low[pand];
      ch[2] = s_pan_high[pand];
      ch[3] = s_pan_high[pan];
      ch[4] = s_pan_low[spand];
      ch[5] = s_pan_low[span];
   }
   else if (s_mix.tv_sound == MIX_SURROUND6)
   {
      uint32_t left  = pan * 2 > 0x7F ? 0x7F : pan * 2;
      uint32_t right = pand * 2 >= 0x7E ? 0x7F : pand * 2;
      uint32_t back  = (pan < 64 ? 64 - pan : pan - 64) * 2;
      back           = back > 0x7F ? 0x7F : back;
      ch[0] = (int16_t)(s_pan[left] + s_pan[spand]);
      ch[1] = (int16_t)(s_pan[right] + s_pan[spand]);
      ch[2] = (int16_t)(s_pan[span] + s_pan[pan]);
      ch[3] = (int16_t)(s_pan[span] + s_pan[pand]);
      ch[4] = (int16_t)(s_pan[back] + s_pan[spand]);
      ch[5] = 0;
   }
   else
   {
      /* stereo, and what is not surround */
      ch[0] = s_pan[pan];
      ch[1] = s_pan[pand];
      ch[2] = 0;
      ch[3] = 0;
      ch[4] = s_pan[spand];
      ch[5] = s_pan[span];
   }
}

int mix_init(void)
{
   int i;
   if (s_mix.initialized)
      return 0;
   s_mix.max_voices = MIX_VOICES;
   for (i = 0; i < s_mix.max_voices; i++)
      mix_reset(&s_mix.channel[i]);
   s_mix.initialized = 1;
   s_mix.tv_sound    = MIX_STEREO;
   s_mix.drc_sound   = MIX_STEREO;
   s_mix.rmt_sound   = MIX_MONO;
   return 1;
}

int mix_set_sound_mode(uint32_t mode)
{
   int r = 0;
   if (mode == MIX_SURROUND || mode == MIX_DPL2)
      mode = MIX_STEREO;
   if (mode != MIX_MONO && mode != MIX_STEREO)
   {
      mode = MIX_STEREO;
      r    = 1;
   }
   s_mix.tv_sound = mode;
   return r;
}

int mix_set_device_sound_mode(uint32_t device, uint32_t mode)
{
   if (device == MIX_DEV_TV)
   {
      int r = MIX_SET_TV;
      if (mode > MIX_SURROUND6)
      {
         mode = MIX_STEREO;
         r   |= MIX_SET_INVALID;
      }
      s_mix.tv_sound = mode;
      return r;
   }
   if (device == MIX_DEV_DRC)
   {
      int r = MIX_SET_DRC;
      if (mode > MIX_SURROUND)
      {
         mode = MIX_STEREO;
         r   |= MIX_SET_INVALID;
      }
      s_mix.drc_sound = mode;
      return r;
   }
   if (device == MIX_DEV_RMT)
   {
      s_mix.rmt_sound = MIX_MONO;
      return mode != MIX_MONO ? MIX_SET_INVALID : 0;
   }
   return MIX_SET_NODEV;
}

void mix_apply_sound_mode(mix_channel_t *ch, int changed)
{
   int i;
   if (changed & MIX_SET_TV)
   {
      ch->tv_mode |= MODE_VOLUME;
      mix_pan(&ch->tv_control, MIX_DEV_TV, ch->tv_channels);
   }
   if (changed & MIX_SET_DRC)
      for (i = 0; i < 2; i++)
      {
         ch->drc_mode[i] |= MODE_VOLUME;
         mix_pan(&ch->drc_control[i], MIX_DEV_DRC, ch->drc_channels[i]);
      }
}

void mix_assign(mix_channel_t *ch, uint32_t voice)
{
   mix_reset(ch);
   ch->voice = voice;
}

void mix_init_input(mix_channel_t *ch, uint32_t input, uint32_t mode)
{
   ch->update_mode = (mode & MODE_MUTE) | MODE_INPUT;
   ch->input_level = (int16_t)input;
}

void mix_init_channel(mix_channel_t *ch, uint32_t voice, uint32_t flags,
      int32_t input, int32_t aux1, int32_t aux2, int32_t aux3, int32_t pan,
      int32_t span, int32_t fader)
{
   mix_assign(ch, voice);
   mix_init_input(ch, (uint32_t)input, flags);
   ch->tv_control.aux[0] = (int16_t)aux1;
   ch->tv_control.aux[1] = (int16_t)aux2;
   ch->tv_control.aux[2] = (int16_t)aux3;
   ch->tv_control.pan    = (int16_t)pan;
   ch->tv_control.span   = (int16_t)span;
   ch->tv_control.fader  = (int16_t)fader;
   ch->tv_mode           = (flags & MODE_PREFADER) | MODE_VOLUME;
   mix_pan(&ch->tv_control, MIX_DEV_TV, ch->tv_channels);
}

void mix_drc_init(mix_channel_t *ch, uint32_t flags, int32_t aux,
      int32_t pan, int32_t fader)
{
   mix_reset_drc(ch, 0);
   ch->drc_control[0].aux[0] = (int16_t)aux;
   ch->drc_control[0].pan    = (int16_t)pan;
   ch->drc_control[0].fader  = (int16_t)fader;
   ch->drc_mode[0]           = (flags & MODE_PREFADER) | MODE_VOLUME;
   mix_pan(&ch->drc_control[0], MIX_DEV_DRC, ch->drc_channels[0]);
}

void mix_set_input(mix_channel_t *ch, int32_t input)
{
   ch->input_level  = (int16_t)input;
   ch->update_mode |= MODE_INPUT;
}

static INLINE int16_t rds16(const uint8_t *p)
{
   return (int16_t)(((uint32_t)p[0] << 8) | p[1]);
}

/* the control's pan, span, fader and aux sends; not its LFE */
static void take_ctl(mix_ctl_t *c, const uint8_t *g)
{
   c->aux[0] = rds16(g);
   c->aux[1] = rds16(g + 2);
   c->aux[2] = rds16(g + 4);
   c->pan    = rds16(g + 6);
   c->span   = rds16(g + 8);
   c->fader  = rds16(g + 10);
}

int mix_init_device(mix_channel_t *ch, uint32_t voice, uint32_t device,
      uint32_t index, const uint8_t *control, uint32_t mode)
{
   ch->voice = voice;
   if (device == MIX_DEV_TV)
   {
      mix_reset_tv(ch);
      take_ctl(&ch->tv_control, control);
      mix_pan(&ch->tv_control, MIX_DEV_TV, ch->tv_channels);
      ch->tv_mode = (mode & 0xF) | MODE_VOLUME;
      return 1;
   }
   if (device == MIX_DEV_DRC)
   {
      if (index >= 2)
         return -1;
      mix_reset_drc(ch, (int)index);
      take_ctl(&ch->drc_control[index], control);
      mix_pan(&ch->drc_control[index], MIX_DEV_DRC, ch->drc_channels[index]);
      ch->drc_mode[index] = (mode & 0xF) | MODE_VOLUME;
      return 0;
   }
   if (device == MIX_DEV_RMT)
   {
      if (index >= 4)
         return -1;
      mix_reset_rmt(ch, (int)index);
      take_ctl(&ch->rmt_control[index], control);
      mix_pan(&ch->rmt_control[index], MIX_DEV_RMT, ch->rmt_channels[index]);
      ch->rmt_mode[index] = mode & 0xF;
      return 0;
   }
   return -1;
}

int mix_set(mix_channel_t *ch, uint32_t device, uint32_t index, int which,
      uint32_t aux, int32_t value)
{
   mix_ctl_t *c;
   uint32_t *mode;
   int16_t *pans;
   int16_t *field;
   int16_t v = (int16_t)value;
   /* the TV's alone has an LFE */
   if (which == MIX_LFE && device != MIX_DEV_TV)
      return -2;
   if (device == MIX_DEV_TV && index == 0)
   {
      c    = &ch->tv_control;
      mode = &ch->tv_mode;
      pans = ch->tv_channels;
   }
   else if (device == MIX_DEV_DRC && index < 2)
   {
      c    = &ch->drc_control[index];
      mode = &ch->drc_mode[index];
      pans = ch->drc_channels[index];
   }
   else if (device == MIX_DEV_RMT && index < 4)
   {
      c    = &ch->rmt_control[index];
      mode = &ch->rmt_mode[index];
      pans = ch->rmt_channels[index];
   }
   else
      return -1;
   switch (which)
   {
      case MIX_FADER: field = &c->fader; break;
      case MIX_PAN:   field = &c->pan;   break;
      case MIX_SPAN:  field = &c->span;  break;
      case MIX_LFE:   field = &c->lfe;   break;
      case MIX_AUX:
         if (aux >= 3)
            return -1;
         field = &c->aux[aux];
         break;
      default:
         return -1;
   }
   if (*field == v)
      return 0;
   *field = v;
   if (which == MIX_PAN || which == MIX_SPAN)
      mix_pan(c, (int)device, pans);
   *mode |= MODE_VOLUME;
   return 1;
}

/* the TV's volume targets of its pans, fader, aux sends and LFE */
static void tv_targets(mix_channel_t *ch)
{
   const mix_ctl_t *c = &ch->tv_control;
   const int16_t *p   = ch->tv_channels;
   mix_vol_t (*v)[6]  = ch->tv_volume;
   int32_t f          = c->fader;
   uint32_t mode      = s_mix.tv_sound;
   int i, j;

   if (mode == MIX_MONO || mode == MIX_STEREO || mode == MIX_SURROUND)
   {
      /* mono takes the centre alone; the rear at -12 dB at least */
      int32_t c4 = p[4] < -0x78 ? -0x78 : p[4];
      int32_t l  = mode == MIX_MONO ? c4 : c4 + p[0];
      int32_t r  = mode == MIX_MONO ? c4 : c4 + p[1];
      for (i = 0; i < 4; i++)
      {
         int32_t base = f;
         if (i > 0)
            base = ((ch->tv_mode & (1u << (i - 1))) ? 0 : f) + c->aux[i - 1];
         v[i][0].target = (uint16_t)mix_translate(l + base);
         v[i][1].target = (uint16_t)mix_translate(r + base);
         for (j = 2; j < 6; j++)
            v[i][j].target = 0;
      }
   }
   else if (mode == MIX_DPL2)
   {
      /* two aux buses */
      for (i = 0; i < 3; i++)
      {
         int32_t base = f;
         if (i > 0)
            base = ((ch->tv_mode & (1u << (i - 1))) ? 0 : f) + c->aux[i - 1];
         v[i][0].target = (uint16_t)mix_translate(base + p[4] + p[0]);
         v[i][1].target = (uint16_t)mix_translate(base + p[4] + p[1]);
         v[i][2].target = (uint16_t)mix_translate(base + p[5] + p[2]);
         v[i][3].target = (uint16_t)mix_translate(base + p[5] + p[3]);
         v[i][4].target = 0;
         v[i][5].target = 0;
      }
   }
   else if (mode == MIX_SURROUND6)
   {
      for (i = 0; i < 4; i++)
      {
         int32_t base = f;
         if (i > 0)
            base = ((ch->tv_mode & (1u << (i - 1))) ? 0 : f) + c->aux[i - 1];
         for (j = 0; j < 5; j++)
            v[i][j].target = (uint16_t)mix_translate(base + p[j]);
         v[i][5].target = (uint16_t)mix_translate(base + c->lfe);
      }
   }
}

int mix_update_tv(mix_channel_t *ch, int32_t samples, uint8_t *mix)
{
   int landed = 0;
   int i, j;
   if (ch->tv_mode & MODE_APPLY)
   {
      for (i = 0; i < 4; i++)
         for (j = 0; j < 6; j++)
            ch->tv_volume[i][j].volume = ch->tv_volume[i][j].target;
      ch->tv_mode &= ~MODE_APPLY;
      landed       = 1;
   }
   if (ch->tv_mode & MODE_VOLUME)
   {
      tv_targets(ch);
      ch->tv_mode &= ~MODE_VOLUME;
      ch->tv_mode |= MODE_APPLY;
   }
   else if (!landed)
      return 0;
   if (samples <= 0)
      samples = 1;
   /* channel by channel, bus by bus: the volume and its ramp to the
    * target over the frame */
   for (j = 0; j < 6; j++)
      for (i = 0; i < 4; i++)
      {
         uint8_t *m      = mix + (j * 4 + i) * 4;
         uint32_t vol    = ch->tv_volume[i][j].volume;
         int32_t delta   = ((int32_t)ch->tv_volume[i][j].target
               - (int32_t)vol) / samples;
         m[0] = (uint8_t)(vol >> 8);
         m[1] = (uint8_t)vol;
         m[2] = (uint8_t)((uint32_t)delta >> 8);
         m[3] = (uint8_t)delta;
      }
   return 1;
}

int mix_update_ve(mix_channel_t *ch, int32_t samples, uint8_t *ve)
{
   int32_t delta;
   int landed = 0;
   if (ch->update_mode & MODE_VE)
   {
      ch->volume.volume = ch->volume.target;
      ch->update_mode  &= ~MODE_VE;
      landed            = 1;
   }
   if (ch->update_mode & MODE_INPUT)
   {
      ch->volume.target = (uint16_t)((ch->update_mode & MODE_MUTE) ? 0
            : mix_translate(ch->input_level));
      ch->update_mode  &= ~MODE_INPUT;
      ch->update_mode  |= MODE_VE;
   }
   else if (!landed)
      return 0;
   if (samples <= 0)
      samples = 1;
   delta = ((int32_t)ch->volume.target - (int32_t)ch->volume.volume)
      / samples;
   ve[0] = (uint8_t)(ch->volume.volume >> 8);
   ve[1] = (uint8_t)ch->volume.volume;
   ve[2] = (uint8_t)((uint32_t)delta >> 8);
   ve[3] = (uint8_t)delta;
   return 1;
}
