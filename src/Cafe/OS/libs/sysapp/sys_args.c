/* sysapp's arguments, system applications and UPIDs (sys_args.h). C89. */

#include <string.h>

#include "sys_args.h"

/* atol's reading of the digits of a size: spaces, a sign, the digits up
 * to the first that is not; -1 for a negative or one past the largest */
static int32_t size_value(const uint8_t *s, int32_t len)
{
   int32_t i   = 0;
   int neg     = 0;
   int32_t v   = 0;
   while (i < len && (s[i] == ' ' || (s[i] >= '\t' && s[i] <= '\r')))
      i++;
   if (i < len && (s[i] == '+' || s[i] == '-'))
   {
      neg = s[i] == '-';
      i++;
   }
   while (i < len && s[i] >= '0' && s[i] <= '9')
   {
      v = v * 10 + (s[i] - '0');
      if (v >= SYS_ARG_DATA_MAX)
         return -1;
      i++;
   }
   return neg && v ? -1 : v;
}

int sys_args_parse(const uint8_t *data, int32_t size, sys_arg_cb_t cb,
      void *ctx)
{
   int32_t idx = size - 1;
   while (idx >= 0)
   {
      char name[SYS_ARG_NAME_MAX + 4];
      int32_t start;
      int32_t cur;
      int32_t len;
      int32_t argsize;
      if (data[idx] != '>')
         return 1;
      /* the tag's '<' */
      start = idx;
      do
      {
         if (--start < 0)
            return 1;
      } while (data[start] != '<');
      start++;
      /* its name, to a space or the '>' */
      for (cur = start; data[cur] != ' ' && data[cur] != '>'; cur++)
      {
         if (cur - start >= SYS_ARG_NAME_MAX)
            return 1;
         name[cur - start] = (char)data[cur];
      }
      if (cur - start >= SYS_ARG_NAME_MAX)
         return 1;
      name[cur - start] = '\0';
      while (data[cur] == ' ')
         cur++;
      if (data[cur] == '>')
         argsize = 0;
      else if (size - cur >= 5 && memcmp(data + cur, "size", 4) == 0)
      {
         cur += 4;
         while (data[cur] == ' ' || data[cur] == '=')
            cur++;
         len = idx - cur;
         if (len < 0 || len >= 30)
            return 1;
         argsize = size_value(data + cur, len);
         if (argsize < 0)
            return 1;
      }
      else
         return 1;
      /* its data before the '<' */
      if (start < argsize + 1)
         return 1;
      idx = start - argsize - 1;
      if (cb)
         cb(ctx, name, data + idx, (uint32_t)argsize);
      idx--;
   }
   return 0;
}

static const uint64_t sys_apps[SYS_APP_COUNT][3] =
{
   /* Japan, the Americas, Europe */
#define SYS_APP(hi, lo) \
   { ((uint64_t)(hi) << 32) | (lo), ((uint64_t)(hi) << 32) | ((lo) + 0x100), \
     ((uint64_t)(hi) << 32) | ((lo) + 0x200) }
   SYS_APP(0x50010, 0x10040000), /* Wii U Menu */
   SYS_APP(0x50010, 0x10047000), /* System Settings */
   SYS_APP(0x50010, 0x10048000), /* Parental Controls */
   SYS_APP(0x50010, 0x10049000), /* User Settings */
   SYS_APP(0x50010, 0x1004A000), /* Mii Maker */
   SYS_APP(0x50010, 0x1004B000), /* Account Settings */
   SYS_APP(0x50010, 0x1004C000), /* Daily Log */
   SYS_APP(0x50010, 0x1004D000), /* Notifications */
   SYS_APP(0x50010, 0x1004E000), /* Health and Safety Information */
   SYS_APP(0x5001B, 0x10059000), /* Wii U Electronic Manual */
   SYS_APP(0x50010, 0x1005A000), /* Wii U Chat */
   SYS_APP(0x50010, 0x10062000)  /* Software/Data Transfer */
#undef SYS_APP
};

uint64_t sys_app_title_id(uint32_t app, uint32_t region)
{
   if (app >= SYS_APP_COUNT)
      return 0;
   if (region == 1)
      return sys_apps[app][0];
   if (region == 4 || region == 8)
      return sys_apps[app][2];
   return sys_apps[app][1];
}

int32_t sys_upid(uint64_t title_id)
{
   static const uint8_t applets[10] = { 5, 6, 8, 3, 0xA, 0xB, 9, 4, 0xC, 7 };
   uint32_t hi   = (uint32_t)(title_id >> 32);
   uint32_t lo   = (uint32_t)title_id;
   uint32_t type = hi & 0xFF;
   uint32_t id   = (lo >> 12) & 0xFFFF;
   if ((hi & 0xFFFF0000u) != 0x50000u || (lo & 0xF0000000u) != 0x10000000u)
      return -1;
   switch (type)
   {
      case 0x30: /* an applet */
         if (id >= 0x10 && id <= 0x19)
            return applets[id - 0x10];
         if (id >= 0x21 && id <= 0x29)
            return applets[id - 0x20];
         return -1;
      case 0x10: /* a system application: the Wii U Menu's own */
         return id == 0x40 ? 2 : 0xF;
      case 0x00:
      case 0x02:
         return 0xF;
      default:
         return -1;
   }
}
