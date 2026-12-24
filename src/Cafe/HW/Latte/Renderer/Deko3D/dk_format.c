/* Formats for the deko3d renderer (dk_format.h). C89. */

#include <vulkan/vulkan_core.h>

#include "dk_format.h"
#include "../latte_format.h"

uint32_t dk_format_caps(void)
{
   return LATTE_CAP_BC1 | LATTE_CAP_BC2 | LATTE_CAP_BC3 | LATTE_CAP_BC4 | LATTE_CAP_BC5
      | LATTE_CAP_D24_UNORM_S8_UINT;
}

DkImageFormat dk_format_from_vk(unsigned vk)
{
   switch (vk)
   {
      case VK_FORMAT_R8_UNORM:                 return DkImageFormat_R8_Unorm;
      case VK_FORMAT_R8_SNORM:                 return DkImageFormat_R8_Snorm;
      case VK_FORMAT_R8_UINT:                  return DkImageFormat_R8_Uint;
      case VK_FORMAT_R8G8_UNORM:               return DkImageFormat_RG8_Unorm;
      case VK_FORMAT_R8G8_SNORM:               return DkImageFormat_RG8_Snorm;
      case VK_FORMAT_R8G8B8A8_UNORM:           return DkImageFormat_RGBA8_Unorm;
      case VK_FORMAT_R8G8B8A8_SNORM:           return DkImageFormat_RGBA8_Snorm;
      case VK_FORMAT_R8G8B8A8_UINT:            return DkImageFormat_RGBA8_Uint;
      case VK_FORMAT_R8G8B8A8_SINT:            return DkImageFormat_RGBA8_Sint;
      case VK_FORMAT_R8G8B8A8_SRGB:            return DkImageFormat_RGBA8_Unorm_sRGB;
      /* red in the low bits, as Vulkan's A2B10G10R10 */
      case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return DkImageFormat_RGB10A2_Unorm;
      case VK_FORMAT_R16_UNORM:                return DkImageFormat_R16_Unorm;
      case VK_FORMAT_R16_SNORM:                return DkImageFormat_R16_Snorm;
      case VK_FORMAT_R16_UINT:                 return DkImageFormat_R16_Uint;
      case VK_FORMAT_R16_SFLOAT:               return DkImageFormat_R16_Float;
      case VK_FORMAT_R16G16_UNORM:             return DkImageFormat_RG16_Unorm;
      case VK_FORMAT_R16G16_SFLOAT:            return DkImageFormat_RG16_Float;
      case VK_FORMAT_R16G16B16A16_UNORM:       return DkImageFormat_RGBA16_Unorm;
      case VK_FORMAT_R16G16B16A16_SNORM:       return DkImageFormat_RGBA16_Snorm;
      case VK_FORMAT_R16G16B16A16_UINT:        return DkImageFormat_RGBA16_Uint;
      case VK_FORMAT_R16G16B16A16_SFLOAT:      return DkImageFormat_RGBA16_Float;
      case VK_FORMAT_R32_UINT:                 return DkImageFormat_R32_Uint;
      case VK_FORMAT_R32_SFLOAT:               return DkImageFormat_R32_Float;
      case VK_FORMAT_R32G32_UINT:              return DkImageFormat_RG32_Uint;
      case VK_FORMAT_R32G32_SFLOAT:            return DkImageFormat_RG32_Float;
      case VK_FORMAT_R32G32B32A32_UINT:        return DkImageFormat_RGBA32_Uint;
      case VK_FORMAT_R32G32B32A32_SFLOAT:      return DkImageFormat_RGBA32_Float;
      case VK_FORMAT_B10G11R11_UFLOAT_PACK32:  return DkImageFormat_RG11B10_Float;
      case VK_FORMAT_D16_UNORM:                return DkImageFormat_Z16;
      case VK_FORMAT_D32_SFLOAT:               return DkImageFormat_ZF32;
      case VK_FORMAT_D24_UNORM_S8_UINT:        return DkImageFormat_Z24S8;
      case VK_FORMAT_D32_SFLOAT_S8_UINT:       return DkImageFormat_ZF32_X24S8;
      case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:     return DkImageFormat_RGBA_BC1;
      case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:      return DkImageFormat_RGBA_BC1_sRGB;
      case VK_FORMAT_BC2_UNORM_BLOCK:          return DkImageFormat_RGBA_BC2;
      case VK_FORMAT_BC2_SRGB_BLOCK:           return DkImageFormat_RGBA_BC2_sRGB;
      case VK_FORMAT_BC3_UNORM_BLOCK:          return DkImageFormat_RGBA_BC3;
      case VK_FORMAT_BC3_SRGB_BLOCK:           return DkImageFormat_RGBA_BC3_sRGB;
      case VK_FORMAT_BC4_UNORM_BLOCK:          return DkImageFormat_R_BC4_Unorm;
      case VK_FORMAT_BC4_SNORM_BLOCK:          return DkImageFormat_R_BC4_Snorm;
      case VK_FORMAT_BC5_UNORM_BLOCK:          return DkImageFormat_RG_BC5_Unorm;
      case VK_FORMAT_BC5_SNORM_BLOCK:          return DkImageFormat_RG_BC5_Snorm;
      default:                                 return DkImageFormat_None;
   }
}

bool dk_format_is_depth(DkImageFormat f)
{
   return f == DkImageFormat_Z16 || f == DkImageFormat_ZF32 || f == DkImageFormat_Z24S8
      || f == DkImageFormat_ZF32_X24S8 || f == DkImageFormat_Z24X8 || f == DkImageFormat_S8;
}

bool dk_format_has_stencil(DkImageFormat f)
{
   return f == DkImageFormat_Z24S8 || f == DkImageFormat_ZF32_X24S8 || f == DkImageFormat_S8;
}

bool dk_format_is_compressed(DkImageFormat f)
{
   return dk_format_block_side(f) == 4;
}

unsigned dk_format_block_side(DkImageFormat f)
{
   switch (f)
   {
      case DkImageFormat_RGBA_BC1:
      case DkImageFormat_RGBA_BC1_sRGB:
      case DkImageFormat_RGBA_BC2:
      case DkImageFormat_RGBA_BC2_sRGB:
      case DkImageFormat_RGBA_BC3:
      case DkImageFormat_RGBA_BC3_sRGB:
      case DkImageFormat_R_BC4_Unorm:
      case DkImageFormat_R_BC4_Snorm:
      case DkImageFormat_RG_BC5_Unorm:
      case DkImageFormat_RG_BC5_Snorm:
         return 4;
      default:
         return 1;
   }
}

unsigned dk_format_block_bytes(DkImageFormat f)
{
   switch (f)
   {
      case DkImageFormat_R8_Unorm:
      case DkImageFormat_R8_Snorm:
      case DkImageFormat_R8_Uint:
      case DkImageFormat_R8_Sint:
      case DkImageFormat_S8:
         return 1;
      case DkImageFormat_RG8_Unorm:
      case DkImageFormat_RG8_Snorm:
      case DkImageFormat_RG8_Uint:
      case DkImageFormat_RG8_Sint:
      case DkImageFormat_R16_Unorm:
      case DkImageFormat_R16_Snorm:
      case DkImageFormat_R16_Uint:
      case DkImageFormat_R16_Sint:
      case DkImageFormat_R16_Float:
      case DkImageFormat_Z16:
         return 2;
      case DkImageFormat_RGBA_BC1:
      case DkImageFormat_RGBA_BC1_sRGB:
      case DkImageFormat_R_BC4_Unorm:
      case DkImageFormat_R_BC4_Snorm:
      case DkImageFormat_RG32_Uint:
      case DkImageFormat_RG32_Sint:
      case DkImageFormat_RG32_Float:
      case DkImageFormat_RGBA16_Unorm:
      case DkImageFormat_RGBA16_Snorm:
      case DkImageFormat_RGBA16_Uint:
      case DkImageFormat_RGBA16_Sint:
      case DkImageFormat_RGBA16_Float:
      case DkImageFormat_ZF32_X24S8:
         return 8;
      case DkImageFormat_RGBA_BC2:
      case DkImageFormat_RGBA_BC2_sRGB:
      case DkImageFormat_RGBA_BC3:
      case DkImageFormat_RGBA_BC3_sRGB:
      case DkImageFormat_RG_BC5_Unorm:
      case DkImageFormat_RG_BC5_Snorm:
      case DkImageFormat_RGBA32_Uint:
      case DkImageFormat_RGBA32_Sint:
      case DkImageFormat_RGBA32_Float:
         return 16;
      default:
         /* the 32-bit ones: RGBA8, RG16, R32, the packed ones, Z24S8, ZF32 */
         return 4;
   }
}

DkImageFormat dk_format_raw(DkImageFormat f)
{
   if (dk_format_is_depth(f) || dk_format_is_compressed(f))
      return DkImageFormat_None;
   switch (dk_format_block_bytes(f))
   {
      case 1:  return DkImageFormat_R8_Uint;
      case 2:  return DkImageFormat_R16_Uint;
      case 4:  return DkImageFormat_R32_Uint;
      case 8:  return DkImageFormat_RG32_Uint;
      default: return DkImageFormat_RGBA32_Uint;
   }
}

bool dk_vertex_format(unsigned vk, DkVtxAttribSize *size, DkVtxAttribType *type)
{
   *type = DkVtxAttribType_Uint;
   switch (vk)
   {
      case VK_FORMAT_R8_UINT:             *size = DkVtxAttribSize_1x8;  return true;
      case VK_FORMAT_R8G8_UINT:           *size = DkVtxAttribSize_2x8;  return true;
      case VK_FORMAT_R8G8B8_UINT:         *size = DkVtxAttribSize_3x8;  return true;
      case VK_FORMAT_R8G8B8A8_UINT:       *size = DkVtxAttribSize_4x8;  return true;
      case VK_FORMAT_R16_UINT:            *size = DkVtxAttribSize_1x16; return true;
      case VK_FORMAT_R16G16_UINT:         *size = DkVtxAttribSize_2x16; return true;
      case VK_FORMAT_R16G16B16_UINT:      *size = DkVtxAttribSize_3x16; return true;
      case VK_FORMAT_R16G16B16A16_UINT:   *size = DkVtxAttribSize_4x16; return true;
      case VK_FORMAT_R32_UINT:            *size = DkVtxAttribSize_1x32; return true;
      case VK_FORMAT_R32G32_UINT:         *size = DkVtxAttribSize_2x32; return true;
      case VK_FORMAT_R32G32B32_UINT:      *size = DkVtxAttribSize_3x32; return true;
      case VK_FORMAT_R32G32B32A32_UINT:   *size = DkVtxAttribSize_4x32; return true;
      default:
         *type = DkVtxAttribType_None;
         return false;
   }
}
