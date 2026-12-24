/* The deko3d renderer's C89 layers and uam linked into a Switch program
 * (run_tests.sh): a stage compiled by the bridge to uam and read, a device
 * made on deko3d's. Not run - there is no Switch here - but linked, so
 * that a layer or uam calling what libnx and newlib do not have fails.
 * C89. */

#include <string.h>

#include "Deko3D/dk_uam.h"
#include "Deko3D/dk_dksh.h"
#include "Deko3D/dk_device.h"
#include "Deko3D/dk_present.h"

static unsigned char s_module[65536];

int main(void)
{
   static const char src[] = "#version 460\nlayout(location = 0) out vec4 c;\nvoid main() { c = vec4(1.0); }\n";
   char err[128];
   dk_dksh m;
   DkDeviceMaker dm;
   dk_device_config c;
   dk_device *d;
   size_t n = dk_uam_compile(DK_GLSL_FRAGMENT, src, s_module, sizeof(s_module), err, sizeof(err));
   dkDeviceMakerDefaults(&dm);
   dm.flags = DkDeviceFlags_DepthZeroToOne | DkDeviceFlags_OriginUpperLeft;
   memset(&c, 0, sizeof(c));
   c.cmd_bytes = c.data_bytes = c.image_bytes = c.code_bytes = 1 << 20;
   c.images = c.samplers = 64;
   d = dk_device_new(dkDeviceCreate(&dm), &c, true);
   if (!n || !dk_dksh_read(s_module, n, &m) || !d)
      return 1;
   dk_present_free(dk_present_new(NULL, d));
   dk_device_free(d);
   return 0;
}
