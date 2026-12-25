/* The deko3d renderer's C89 layers on a host deko3d (dk_mock.c), which
 * records what they ask of it and passes fences only as far as the test
 * says:
 *  - dk_glsl: the decompiler's GLSL as uam takes it (sets gone, storage
 *    buffers numbered from 0 in the order of their bindings, the vertex and
 *    geometry stages' biased lookups at the bias's level, the SPIR-V
 *    intrinsics gone), and what it refuses
 *  - dk_format, dk_state: Vulkan's formats and state in deko3d's terms
 *  - dk_device: the data ring handing out room only once the GPU is past
 *    it, the command memory, descriptors reused only after the GPU, the
 *    sampler table finding a sampler again, the code arena
 *  - dk_bind: a flush records only what changed, everything after a submit
 *  - dk_buffer: uploads in pieces, overlapping copies by way of the ring,
 *    index granules and query results only once the GPU is done
 *  - dk_present: a published frame handed over once, the one it replaced
 *    freed, a shown one freed only once the frontend waited its index and
 *    shows another, a frame with no free image not handed over
 *  - dk_dksh: a module read, one cut short refused.
 * C89. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dk_mock.h"
#include "Deko3D/dk_glsl.h"
#include "Deko3D/dk_format.h"
#include "Deko3D/dk_state.h"
#include "Deko3D/dk_device.h"
#include "Deko3D/dk_bind.h"
#include "Deko3D/dk_buffer.h"
#include "Deko3D/dk_texture.h"
#include "Deko3D/dk_present.h"
#include "Deko3D/dk_dksh.h"
#include "latte_format.h"

static int s_fails;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static char s_out[1 << 16];

static size_t rewrite(const char *src, enum dk_glsl_stage stage)
{
   char err[128];
   return dk_glsl_rewrite(src, strlen(src), stage, s_out, sizeof(s_out), err, sizeof(err));
}

static void test_glsl(void)
{
   static const char *const frag_lines[] = {
      "#version 430\n",
      "#extension GL_EXT_spirv_intrinsics: enable\n",
      "spirv_execution_mode(capabilities = [4467], extensions = [\"SPV_KHR_float_controls\"], 4462, 32);\n",
      "#define TEXTURE_LAYOUT(__glLocation, __vkSet, __vkLocation) layout(set = __vkSet, binding = __vkLocation)\n",
      "layout(set = 1, binding = 0) uniform ufBlock\n{\nuniform ivec4 uf_remappedPS[2];\n};\n",
      "layout(set = 1, binding = 9, std430) readonly buffer uniformBlockPS3\n{\nvec4 uf_blockPS3[];\n};\n",
      "layout(set = 1, binding = 5, std430) readonly buffer uniformBlockPS1\n{\nvec4 uf_blockPS1[];\n};\n",
      "layout(set = 1, binding = 12) buffer StreamoutBuffer\n{\nint sb_buffer[];\n};\n",
      "TEXTURE_LAYOUT(0, 1, 1) uniform sampler2D textureUnitPS0;\n",
      "void main() { vec4 c = texture(textureUnitPS0, vec2(0.5), 1.0); vec2 offset = vec2(0.0); }\n"
   };
   char frag[2048];
   static const char *const vert_lines[] = {
      "#version 430\n",
      "TEXTURE_LAYOUT(0, 0, 1) uniform sampler2D textureUnitVS0;\n",
      "TEXTURE_LAYOUT(1, 0, 2) uniform samplerCubeArrayShadow textureUnitVS1;\n",
      "void main() { vec4 a = texture(textureUnitVS0, vec2(0.5), 2.0); float b = texture(textureUnitVS1, vec4(1.0), 0.5);\n",
      "vec4 c = texture(textureUnitVS0, vec2(0.25)); vec2 l = textureQueryLod(textureUnitVS0, vec2(0.5));\n",
      "vec4 d = textureOffset(textureUnitVS0, vec2(f(1, 2)), ivec2(1, -1), texture(textureUnitVS0, vec2(0.0), 3.0).x);\n",
      "vec4 e = dFdx(a) + dFdy(a.xyzw) + vec4(fwidth(b)); float dFdxy = 1.0; }\n"
   };
   char vert[2048];
   char many[4096];
   int32_t bindings[3];
   size_t n;
   unsigned i;
   char err[128];

   frag[0] = '\0';
   for (i = 0; i < sizeof(frag_lines) / sizeof(frag_lines[0]); i++)
      strcat(frag, frag_lines[i]);
   n = rewrite(frag, DK_GLSL_FRAGMENT);
   CHECK(n > 0);
   CHECK(strncmp(s_out, "#version 460\n#define VULKAN 100\n", 32) == 0);
   CHECK(strstr(s_out, "#define gl_VertexIndex gl_VertexID") != NULL);
   CHECK(strstr(s_out, "#line 2\n") != NULL);
   CHECK(strstr(s_out, "(set =") == NULL && strstr(s_out, "set = __vkSet") == NULL);
   CHECK(strstr(s_out, "spirv_execution_mode") == NULL && strstr(s_out, "GL_EXT_spirv_intrinsics") == NULL);
   CHECK(strstr(s_out, "layout(binding = __vkLocation)") != NULL);
   CHECK(strstr(s_out, "layout(binding = 0) uniform ufBlock") != NULL);
   /* storage by their bindings' order: 5, 9, 12 */
   CHECK(strstr(s_out, "layout(binding = 1, std430) readonly buffer uniformBlockPS3") != NULL);
   CHECK(strstr(s_out, "layout(binding = 0, std430) readonly buffer uniformBlockPS1") != NULL);
   CHECK(strstr(s_out, "layout(binding = 2) buffer StreamoutBuffer") != NULL);
   /* a pixel stage keeps its biased lookups, and a name with "set" in it */
   CHECK(strstr(s_out, "texture(textureUnitPS0, vec2(0.5), 1.0)") != NULL);
   CHECK(strstr(s_out, "vec2 offset = vec2(0.0)") != NULL);
   /* the same line count: each line of the source is one of the output's
    * past the prelude */
   {
      unsigned a = 0, b = 0;
      const char *p;
      for (p = frag; *p; p++)
         a += *p == '\n';
      for (p = s_out; *p; p++)
         b += *p == '\n';
      CHECK(b == a + 4);
   }
   bindings[0] = 9;
   bindings[1] = 5;
   bindings[2] = 12;
   CHECK(dk_glsl_storage_slot(bindings, 3, 5) == 0);
   CHECK(dk_glsl_storage_slot(bindings, 3, 9) == 1);
   CHECK(dk_glsl_storage_slot(bindings, 3, 12) == 2);
   bindings[1] = -1;
   CHECK(dk_glsl_storage_slot(bindings, 3, 12) == 1);

   vert[0] = '\0';
   for (i = 0; i < sizeof(vert_lines) / sizeof(vert_lines[0]); i++)
      strcat(vert, vert_lines[i]);
   n = rewrite(vert, DK_GLSL_VERTEX);
   CHECK(n > 0);
   CHECK(strstr(s_out, "textureLod(textureUnitVS0, vec2(0.5), 2.0)") != NULL);
   /* a shadow cube array's third argument is its reference */
   CHECK(strstr(s_out, "texture(textureUnitVS1, vec4(1.0), 0.5)") != NULL);
   CHECK(strstr(s_out, "texture(textureUnitVS0, vec2(0.25))") != NULL);
   CHECK(strstr(s_out, "vec2 l = vec2(0.0);") != NULL);
   CHECK(strstr(s_out, "textureQueryLod") == NULL);
   CHECK(strstr(s_out, "vec4 e = (0.0 * (a)) + (0.0 * (a.xyzw)) + vec4((0.0 * (b))); float dFdxy = 1.0;") != NULL);
   /* the bias third, the offset last, a lookup in an argument rewritten too */
   CHECK(strstr(s_out, "textureLodOffset(textureUnitVS0, vec2(f(1, 2)), textureLod(textureUnitVS0, vec2(0.0), 3.0).x, ivec2(1, -1))") != NULL);
   /* the same lookups in a pixel stage stay */
   n = rewrite(vert, DK_GLSL_FRAGMENT);
   CHECK(strstr(s_out, "texture(textureUnitVS0, vec2(0.5), 2.0)") != NULL && strstr(s_out, "textureQueryLod(") != NULL);
   CHECK(strstr(s_out, "dFdx(a) + dFdy(a.xyzw) + vec4(fwidth(b))") != NULL);

   /* no version line: the prelude first */
   n = rewrite("void main() {}\n", DK_GLSL_FRAGMENT);
   CHECK(n > 0 && strncmp(s_out, "#version 460\n", 13) == 0 && strstr(s_out, "#line 1\nvoid main() {}\n") != NULL);
   /* no room */
   CHECK(dk_glsl_rewrite(frag, strlen(frag), DK_GLSL_FRAGMENT, s_out, 64, err, sizeof(err)) == 0 && err[0]);
   /* more storage buffers than a stage binds */
   many[0] = '\0';
   strcat(many, "#version 430\n");
   for (i = 0; i < DK_GLSL_STORAGE_SLOTS + 1; i++)
   {
      char line[128];
      sprintf(line, "layout(set = 0, binding = %u, std430) readonly buffer b%u\n{\nvec4 v%u[];\n};\n", i + 2, i, i);
      strcat(many, line);
   }
   CHECK(dk_glsl_rewrite(many, strlen(many), DK_GLSL_FRAGMENT, s_out, sizeof(s_out), err, sizeof(err)) == 0);
   CHECK(strstr(err, "storage") != NULL);
}

static void test_format(void)
{
   DkVtxAttribSize size;
   DkVtxAttribType type;
   CHECK(dk_format_from_vk(VK_FORMAT_R8G8B8A8_UNORM) == DkImageFormat_RGBA8_Unorm);
   CHECK(dk_format_from_vk(VK_FORMAT_R8G8B8A8_SRGB) == DkImageFormat_RGBA8_Unorm_sRGB);
   CHECK(dk_format_from_vk(VK_FORMAT_A2B10G10R10_UNORM_PACK32) == DkImageFormat_RGB10A2_Unorm);
   CHECK(dk_format_from_vk(VK_FORMAT_D24_UNORM_S8_UINT) == DkImageFormat_Z24S8);
   CHECK(dk_format_from_vk(VK_FORMAT_BC3_SRGB_BLOCK) == DkImageFormat_RGBA_BC3_sRGB);
   /* the packed 16-bit layouts are decoded, never chosen */
   CHECK(dk_format_from_vk(VK_FORMAT_R4G4B4A4_UNORM_PACK16) == DkImageFormat_None);
   CHECK(!(dk_format_caps() & (LATTE_CAP_R4G4B4A4_UNORM_PACK | LATTE_CAP_R5G6B5_UNORM_PACK)));
   CHECK(dk_format_block_bytes(DkImageFormat_RGBA_BC1) == 8 && dk_format_block_side(DkImageFormat_RGBA_BC1) == 4);
   CHECK(dk_format_block_bytes(DkImageFormat_RGBA16_Float) == 8 && dk_format_block_side(DkImageFormat_RGBA16_Float) == 1);
   CHECK(dk_format_block_bytes(DkImageFormat_R8_Unorm) == 1 && dk_format_block_bytes(DkImageFormat_RGBA32_Float) == 16);
   CHECK(dk_format_raw(DkImageFormat_RG16_Float) == DkImageFormat_R32_Uint);
   CHECK(dk_format_raw(DkImageFormat_Z24S8) == DkImageFormat_None && dk_format_raw(DkImageFormat_RGBA_BC1) == DkImageFormat_None);
   CHECK(dk_format_is_depth(DkImageFormat_ZF32) && dk_format_has_stencil(DkImageFormat_ZF32_X24S8) && !dk_format_has_stencil(DkImageFormat_Z16));
   CHECK(dk_vertex_format(VK_FORMAT_R16G16B16_UINT, &size, &type) && size == DkVtxAttribSize_3x16 && type == DkVtxAttribType_Uint);
   CHECK(dk_vertex_format(VK_FORMAT_R32G32B32A32_UINT, &size, &type) && size == DkVtxAttribSize_4x32);
   CHECK(!dk_vertex_format(VK_FORMAT_R32G32_SFLOAT, &size, &type));
}

static void test_state(void)
{
   VkPipelineColorBlendAttachmentState att[8];
   DkColorState color;
   DkColorWriteState write;
   DkBlendState blend[8];
   dk_vk_depth ds;
   DkDepthStencilState depth;
   DkRasterizerState raster;
   VkSamplerCreateInfo info;
   DkSampler sampler, again;
   float border[4] = { 0.25f, 0.5f, 0.75f, 1.0f };

   memset(att, 0, sizeof(att));
   att[1].blendEnable = VK_TRUE;
   att[1].srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
   att[1].dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
   att[1].colorBlendOp = VK_BLEND_OP_REVERSE_SUBTRACT;
   att[1].srcAlphaBlendFactor = VK_BLEND_FACTOR_CONSTANT_ALPHA;
   att[1].dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
   att[1].alphaBlendOp = VK_BLEND_OP_MAX;
   att[0].colorWriteMask = 0xF;
   att[1].colorWriteMask = 0x5;
   dk_state_blend(att, &color, &write, blend);
   CHECK(color.blendEnableMask == 2);
   CHECK(write.masks == (0xFu | (0x5u << 4)));
   CHECK(blend[1].colorBlendOp == DkBlendOp_RevSub && blend[1].alphaBlendOp == DkBlendOp_Max);
   CHECK(blend[1].srcColorBlendFactor == DkBlendFactor_SrcAlpha && blend[1].dstColorBlendFactor == DkBlendFactor_InvSrcAlpha);
   CHECK(blend[1].srcAlphaBlendFactor == DkBlendFactor_ConstAlpha && blend[1].dstAlphaBlendFactor == DkBlendFactor_Zero);

   memset(&ds, 0, sizeof(ds));
   ds.cull = VK_CULL_MODE_BACK_BIT;
   ds.front = VK_FRONT_FACE_COUNTER_CLOCKWISE;
   ds.depth_test = VK_TRUE;
   ds.depth_write = VK_TRUE;
   ds.depth_op = VK_COMPARE_OP_LESS_OR_EQUAL;
   ds.stencil_test = VK_TRUE;
   ds.front_pass = VK_STENCIL_OP_INCREMENT_AND_WRAP;
   ds.front_op = VK_COMPARE_OP_EQUAL;
   ds.back_fail = VK_STENCIL_OP_INVERT;
   ds.back_op = VK_COMPARE_OP_NOT_EQUAL;
   dk_state_depth(&depth, &ds);
   CHECK(depth.depthTestEnable && depth.depthWriteEnable && depth.depthCompareOp == DkCompareOp_Lequal);
   CHECK(depth.stencilTestEnable && depth.stencilFrontPassOp == DkStencilOp_IncrWrap && depth.stencilFrontCompareOp == DkCompareOp_Equal);
   CHECK(depth.stencilBackFailOp == DkStencilOp_Invert && depth.stencilBackCompareOp == DkCompareOp_NotEqual);
   ds.depth_test = VK_FALSE;
   dk_state_depth(&depth, &ds);
   CHECK(!depth.depthWriteEnable);

   dk_state_raster(&raster, &ds, true, true);
   CHECK(raster.cullMode == DkFace_Back && raster.frontFace == DkFrontFace_CCW && raster.depthBiasEnableMask == DkPolygonFlag_All);
   CHECK(raster.provokingVertex == DkProvokingVertex_First && !raster.depthClampEnable);
   dk_state_raster(&raster, &ds, false, false);
   CHECK(!raster.depthBiasEnableMask && raster.depthClampEnable);

   memset(&info, 0, sizeof(info));
   info.minFilter = VK_FILTER_LINEAR;
   info.magFilter = VK_FILTER_NEAREST;
   info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
   info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
   info.addressModeV = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
   info.addressModeW = VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
   info.borderColor = VK_BORDER_COLOR_FLOAT_CUSTOM_EXT;
   info.maxLod = 4.0f;
   info.compareEnable = VK_TRUE;
   info.compareOp = VK_COMPARE_OP_GREATER;
   info.anisotropyEnable = VK_TRUE;
   info.maxAnisotropy = 8.0f;
   dk_state_sampler(&sampler, &info, border);
   CHECK(sampler.minFilter == DkFilter_Linear && sampler.magFilter == DkFilter_Nearest && sampler.mipFilter == DkMipFilter_Linear);
   CHECK(sampler.wrapMode[0] == DkWrapMode_ClampToBorder && sampler.wrapMode[1] == DkWrapMode_MirroredRepeat
      && sampler.wrapMode[2] == DkWrapMode_MirrorClampToEdge);
   CHECK(sampler.borderColor[2].value_f == 0.75f && sampler.lodClampMax == 4.0f);
   CHECK(sampler.compareEnable && sampler.compareOp == DkCompareOp_Greater && sampler.maxAnisotropy == 8.0f);
   /* the same create info, the same octets: the sampler table finds it */
   dk_state_sampler(&again, &info, border);
   CHECK(memcmp(&sampler, &again, sizeof(sampler)) == 0);

   CHECK(dk_state_primitive(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN) == DkPrimitive_TriangleFan);
   CHECK(dk_state_primitive(VK_PRIMITIVE_TOPOLOGY_POINT_LIST) == DkPrimitive_Points);
   CHECK(dk_state_primitive(VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY) == DkPrimitive_LineStripAdjacency);
}

static dk_device *make_device(void)
{
   dk_device_config c;
   memset(&c, 0, sizeof(c));
   c.cmd_bytes = 256 * 1024;
   c.data_bytes = 64 * 1024;
   c.image_bytes = 1024 * 1024;
   c.code_bytes = 64 * 1024;
   c.images = 8;
   c.samplers = 4;
   return dk_device_new(mock_device(), &c);
}

static void test_device(void)
{
   dk_device *d;
   dk_alloc a, b;
   DkImageView view;
   DkSampler s1, s2;
   DkShader shader;
   dk_dksh module;
   unsigned char code[512];
   uint32_t slots[8], i, s, g;
   DkMemBlock block;
   uint32_t offset;
   uint64_t v;

   mock_reset();
   d = make_device();
   CHECK(d != NULL);
   if (!d)
      return;
   CHECK(dk_data_capacity(d) == 64 * 1024);
   /* the ring's room comes back only as the GPU passes the submits */
   CHECK(dk_data_alloc(d, 40000, 256, &a));
   CHECK(((uintptr_t)a.cpu & 255) == 0 && (a.gpu & 255) == 0);
   /* nothing recorded: no submit */
   CHECK(dk_device_submit(d) == 0);
   dk_device_cmd(d);
   v = dk_device_submit(d);
   CHECK(v == 1 && dk_device_completed(d) == 0);
   CHECK(dk_data_alloc(d, 20000, 256, &b));
   dk_device_cmd(d);
   dk_device_submit(d);
   /* no room now but what the GPU still reads: the oldest waited for */
   CHECK(g_mock.waits == 0);
   CHECK(dk_data_alloc(d, 30000, 256, &a));
   CHECK(g_mock.waits == 1 && dk_device_completed(d) >= 1);
   /* larger than the ring: refused */
   CHECK(!dk_data_alloc(d, 70000, 256, &a));
   /* a submit with nothing recorded is the last one again */
   mock_gpu_catch_up();
   v = dk_device_submit(d);
   CHECK(dk_device_submit(d) == v);
   CHECK(dk_device_retire(d) == v);
   dk_device_cmd(d);
   CHECK(dk_device_retire(d) == v + 1);
   CHECK(g_mock.ops[OP_DESCRIPTOR_SETS] > 0);

   /* the epoch moves at a submit and where bindings were set elsewhere */
   {
      const uint32_t e = dk_device_epoch(d);
      dk_device_submit(d);
      CHECK(dk_device_epoch(d) == e + 1);
      dk_device_forget_bindings(d);
      CHECK(dk_device_epoch(d) == e + 2);
   }

   /* descriptors: a released slot is handed out again only once the GPU
    * is past what was recorded before its release */
   memset(&view, 0, sizeof(view));
   for (i = 0; i < 8; i++)
      slots[i] = dk_image_descriptor(d, &view);
   CHECK(slots[0] == 0 && slots[7] == 7);
   CHECK(dk_image_descriptor(d, &view) == ~0u);
   dk_device_cmd(d);
   dk_image_descriptor_release(d, slots[3]);
   CHECK(dk_image_descriptor(d, &view) == ~0u);
   dk_device_submit(d);
   CHECK(dk_image_descriptor(d, &view) == ~0u);
   mock_gpu_catch_up();
   CHECK(dk_image_descriptor(d, &view) == slots[3]);

   /* samplers: found again by value, slot 0 where the table is full */
   dkSamplerDefaults(&s1);
   s2 = s1;
   s2.minFilter = DkFilter_Linear;
   s = dk_sampler_descriptor(d, &s1);
   CHECK(s == 1 && dk_sampler_descriptor(d, &s1) == 1);
   CHECK(dk_sampler_descriptor(d, &s2) == 2);
   s2.magFilter = DkFilter_Linear;
   CHECK(dk_sampler_descriptor(d, &s2) == 3);
   s2.lodBias = 1.0f;
   CHECK(dk_sampler_descriptor(d, &s2) == 0);

   /* the draw's barrier: after transfers, with the caches invalidated */
   dk_device_order_draw(d);
   CHECK(g_mock.last_barrier_flags & DkInvalidateFlags_Descriptors);
   dk_device_order(d, DK_WORK_COPY);
   dk_device_order_draw(d);
   CHECK(g_mock.last_barrier_mode == DkBarrier_Full && (g_mock.last_barrier_flags & DkInvalidateFlags_Image));
   g_mock.ops[OP_BARRIER] = 0;
   dk_device_order_draw(d);
   CHECK(g_mock.ops[OP_BARRIER] == 0);

   /* image memory, aligned; released after the GPU */
   g = dk_image_memory(d, 10000, 65536, &block, &offset);
   CHECK(g != ~0u && (offset % 65536) == 0);
   dk_image_memory_release(d, g);
   CHECK(dk_image_memory(d, 1024 * 1024 - 4096, 4096, &block, &offset) == ~0u);
   dk_device_submit(d);
   mock_gpu_catch_up();
   g = dk_image_memory(d, 1024 * 1024 - 4096, 4096, &block, &offset);
   CHECK(g != ~0u);

   /* code: a module's code into the arena, one after the other, refused
    * once the arena is full */
   memset(code, 0, sizeof(code));
   memset(&module, 0, sizeof(module));
   module.control = code;
   module.control_size = 256;
   module.code = code + 256;
   module.code_size = 256;
   CHECK(dk_shader_load(d, &shader, &module));
   {
      uint32_t first;
      memcpy(&first, &shader, 4);
      CHECK(dk_shader_load(d, &shader, &module));
      memcpy(&offset, &shader, 4);
      CHECK(offset == first + 256);
   }
   for (i = 0; i < 300 && dk_shader_load(d, &shader, &module); i++)
      ;
   CHECK(i < 300);
   dk_device_code_reset(d);
   CHECK(dk_shader_load(d, &shader, &module));
   /* code loaded since the last draw: the shader cache invalidated */
   dk_device_order_draw(d);
   CHECK(g_mock.last_barrier_flags & DkInvalidateFlags_Shader);

   dk_device_free(d);
   CHECK(g_mock.blocks == 0);
}

static void test_bind(void)
{
   dk_device *d;
   dk_binds b;
   DkShader vs, ps;
   DkViewport vp;
   DkScissor sc;
   DkImageView targets[8];
   DkRasterizerState raster;
   DkColorState color;
   DkColorWriteState write;
   DkBlendState blend[8];
   DkDepthStencilState ds;
   unsigned n;

   mock_reset();
   d = make_device();
   if (!d)
      return;
   memset(&vs, 0, sizeof(vs));
   memset(&ps, 0, sizeof(ps));
   memset(&vp, 0, sizeof(vp));
   memset(&sc, 0, sizeof(sc));
   memset(targets, 0, sizeof(targets));
   dk_bind_init(&b, d);
   dk_bind_shader(&b, DK_BIND_VERTEX, &vs);
   dk_bind_shader(&b, DK_BIND_PIXEL, &ps);
   dk_bind_texture(&b, DK_BIND_PIXEL, 3, dkMakeTextureHandle(5, 1));
   dk_bind_storage(&b, DK_BIND_PIXEL, 1, 0x1000, 256);
   dk_bind_targets(&b, targets, 1, NULL);
   dk_bind_viewport(&b, &vp, &sc);
   n = dk_bind_flush(&b);
   /* every group: shaders, three stages' textures, storage and uniforms,
    * vertex buffers and layout, targets, viewport, rasterizer, blending,
    * depth, stencil, blend constant, depth bias, point size, restart (no
    * index buffer: none set) */
   CHECK(n == 22);
   CHECK(g_mock.last_texture_count == 4 && g_mock.last_textures[3] == dkMakeTextureHandle(5, 1));
   /* nothing changed: nothing recorded */
   CHECK(dk_bind_flush(&b) == 0);
   /* one texture changed: its stage's textures alone */
   g_mock.ops[OP_BIND_TEXTURES] = 0;
   dk_bind_texture(&b, DK_BIND_PIXEL, 3, dkMakeTextureHandle(6, 1));
   CHECK(dk_bind_flush(&b) == 1 && g_mock.ops[OP_BIND_TEXTURES] == 1);
   /* the slots unbound since are bound as none, up to the last one bound */
   dk_bind_clear_resources(&b);
   dk_bind_texture(&b, DK_BIND_PIXEL, 0, dkMakeTextureHandle(7, 1));
   dk_bind_flush(&b);
   CHECK(g_mock.last_texture_count == 4 && g_mock.last_textures[3] == 0);
   /* a target change orders what is drawn next after what was drawn */
   g_mock.ops[OP_BARRIER] = 0;
   dk_bind_targets(&b, targets, 3, NULL);
   dk_bind_flush(&b);
   CHECK(g_mock.ops[OP_BIND_TARGETS] == 2 && g_mock.ops[OP_BARRIER] == 1);
   /* after a submit, everything again: as many groups as the first flush */
   dk_device_submit(d);
   CHECK(dk_bind_flush(&b) == n);
   CHECK(dk_bind_flush(&b) == 0);
   dk_device_forget_bindings(d);
   CHECK(dk_bind_flush(&b) == n);
   /* the alpha's destination factor is its own, whichever target's */
   dkRasterizerStateDefaults(&raster);
   dkColorStateDefaults(&color);
   dkColorWriteStateDefaults(&write);
   dkDepthStencilStateDefaults(&ds);
   for (n = 0; n < 8; n++)
      dkBlendStateDefaults(&blend[n]);
   dkBlendStateSetFactors(&blend[1], DkBlendFactor_One, DkBlendFactor_InvSrcAlpha, DkBlendFactor_One, DkBlendFactor_One);
   dkBlendStateSetFactors(&blend[2], DkBlendFactor_One, DkBlendFactor_One, DkBlendFactor_One, DkBlendFactor_ConstAlpha);
   dk_bind_states(&b, &raster, &color, &write, blend, &ds);
   dk_bind_flush(&b);
   for (n = 0; n < 8; n++)
      CHECK(g_mock.alpha_dst[n] == blend[n].dstAlphaBlendFactor);
   dk_device_free(d);
}

static void test_buffers(void)
{
   dk_device *d;
   dk_buffers b;
   static unsigned char data[20000];
   uint32_t i1, i2;
   uint64_t samples;
   uint32_t q;

   mock_reset();
   d = make_device();
   if (!d)
      return;
   CHECK(dk_buffers_init(&b, d, 1 << 20, 4096, 4 * DK_INDEX_GRANULE));
   /* in pieces of an eighth of the ring */
   g_mock.ops[OP_COPY_BUFFER] = 0;
   dk_buffers_upload(&b, data, sizeof(data), 100);
   CHECK(g_mock.ops[OP_COPY_BUFFER] == (sizeof(data) + 8191) / 8192);
   CHECK(g_mock.last_copy_dst == b.cache_gpu + 100 + 16384 && g_mock.last_copy_size == sizeof(data) - 16384);
   /* apart: one copy; overlapping: two a piece, by way of the ring, from
    * the end when the destination is past the source */
   g_mock.ops[OP_COPY_BUFFER] = 0;
   dk_buffers_copy(&b, 0, 50000, 1000);
   CHECK(g_mock.ops[OP_COPY_BUFFER] == 1);
   g_mock.ops[OP_COPY_BUFFER] = 0;
   g_mock.copy_count = 0;
   dk_buffers_copy(&b, 0, 4096, 10000);
   CHECK(g_mock.ops[OP_COPY_BUFFER] == 4);
   /* the end first, into the ring and out: every octet of the destination
    * once, read before the pieces before it overwrite it */
   CHECK(g_mock.copies[0].src == b.cache_gpu + 10000 - 8192 && g_mock.copies[0].size == 8192);
   CHECK(g_mock.copies[1].dst == b.cache_gpu + 4096 + 10000 - 8192 && g_mock.copies[1].src == g_mock.copies[0].dst);
   CHECK(g_mock.copies[2].src == b.cache_gpu && g_mock.copies[2].size == 10000 - 8192);
   CHECK(g_mock.copies[3].dst == b.cache_gpu + 4096 && g_mock.copies[3].size == 10000 - 8192);
   /* the other way: from the start */
   g_mock.copy_count = 0;
   dk_buffers_copy(&b, 4096, 0, 10000);
   CHECK(g_mock.copies[0].src == b.cache_gpu + 4096 && g_mock.copies[1].dst == b.cache_gpu);
   CHECK(g_mock.copies[3].dst == b.cache_gpu + 8192 && g_mock.copies[3].size == 10000 - 8192);
   /* past the cache: cut to it */
   dk_buffers_upload(&b, data, 100, (1 << 20) - 10);
   CHECK(g_mock.last_copy_size == 10);

   /* index granules handed out again once the GPU is past their release */
   i1 = dk_index_reserve(&b, 3 * DK_INDEX_GRANULE);
   CHECK(i1 == 0);
   CHECK(dk_index_reserve(&b, 2 * DK_INDEX_GRANULE) == ~0u);
   dk_index_release(&b, i1);
   CHECK(dk_index_reserve(&b, 2 * DK_INDEX_GRANULE) == ~0u);
   dk_device_submit(d);
   mock_gpu_catch_up();
   i2 = dk_index_reserve(&b, 2 * DK_INDEX_GRANULE);
   CHECK(i2 != ~0u);
   CHECK(dk_index_address(&b, i2) == b.index_gpu + i2 && dk_index_memory(&b, i2) == b.index_cpu + i2);

   /* a query's result once the GPU is past its end, the counters' difference */
   q = dk_query_acquire(&b);
   CHECK(q != ~0u);
   dk_query_begin(&b, q);
   dk_query_end(&b, q);
   CHECK(g_mock.ops[OP_REPORT] == 2);
   CHECK(!dk_query_result(&b, q, &samples));
   dk_device_submit(d);
   CHECK(!dk_query_result(&b, q, &samples));
   {
      uint64_t *mem = (uint64_t *)dkMemBlockGetCpuAddr(b.queries);
      mem[q * 4] = 100;
      mem[q * 4 + 2] = 142;
   }
   mock_gpu_catch_up();
   CHECK(dk_query_result(&b, q, &samples) && samples == 42);
   dk_query_release(&b, q);
   dk_buffers_free(&b);
   dk_device_free(d);
}

/* ---- the frontend, as RetroArch's deko3d driver keeps it ---- */

static struct
{
   uint32_t index, frames;
   const DkImage *shown;
   unsigned sets, waits;
} s_fe;

static void fe_set_image(void *handle, const struct retro_deko3d_image *image, const DkFence *fence)
{
   (void)handle;
   (void)fence;
   s_fe.sets++;
   s_fe.shown = image ? image->image : NULL;
}

static uint32_t fe_index(void *handle)
{
   (void)handle;
   return s_fe.index;
}

static uint32_t fe_mask(void *handle)
{
   (void)handle;
   return (1u << s_fe.frames) - 1;
}

static void fe_wait(void *handle)
{
   (void)handle;
   s_fe.waits++;
}

/* a frame presented: the index moves on where the image is new */
static void fe_present(int fresh)
{
   if (fresh)
      s_fe.index = (s_fe.index + 1) % s_fe.frames;
}

static void test_present(void)
{
   struct retro_hw_render_interface_deko3d iface;
   dk_device *d;
   dk_present *p;
   dk_texture *t, *first;
   const DkImage *a;
   unsigned i, sets;

   mock_reset();
   d = make_device();
   if (!d)
      return;
   memset(&s_fe, 0, sizeof(s_fe));
   s_fe.frames = 2;
   memset(&iface, 0, sizeof(iface));
   iface.interface_type = RETRO_HW_RENDER_INTERFACE_DEKO3D;
   iface.interface_version = RETRO_HW_RENDER_INTERFACE_DEKO3D_VERSION;
   iface.device = mock_device();
   iface.set_image = fe_set_image;
   iface.get_sync_index = fe_index;
   iface.get_sync_index_mask = fe_mask;
   iface.wait_sync_index = fe_wait;
   p = dk_present_new(&iface, d);
   CHECK(p != NULL);
   if (!p)
      return;
   /* nothing published: nothing to show */
   CHECK(!dk_present_show(p));
   CHECK(!dk_present_hand_over(p));
   first = dk_present_target(p, 64, 32);
   CHECK(first != NULL && first->made && first->width == 64);
   /* asked again before the hand-over: the same image */
   CHECK(dk_present_target(p, 64, 32) == first);
   CHECK(dk_present_hand_over(p));
   CHECK(g_mock.ops[OP_SIGNAL] >= 1);
   CHECK(dk_present_show(p) && s_fe.sets == 1 && s_fe.shown == &first->image);
   a = s_fe.shown;
   fe_present(1);
   /* no new frame: the last one shown again, not handed over again */
   CHECK(dk_present_show(p) && s_fe.sets == 1);
   fe_present(0);
   /* two frames published before retro_run takes one: the newer handed
    * over, the older free again */
   t = dk_present_target(p, 64, 32);
   CHECK(t != first);
   dk_present_hand_over(p);
   t = dk_present_target(p, 64, 32);
   dk_present_hand_over(p);
   CHECK(dk_present_show(p) && s_fe.sets == 2 && s_fe.shown == &t->image);
   fe_present(1);
   /* the frame shown at first, now under the index the frontend has just
    * waited, freed: it is handed out again */
   sets = 0;
   for (i = 0; i < 2 * DK_PRESENT_SLOTS; i++)
   {
      t = dk_present_target(p, 64, 32);
      CHECK(t != NULL);
      if (!t)
         break;
      /* never the one the frontend shows */
      CHECK(&t->image != s_fe.shown);
      if (&t->image == a)
         sets++;
      dk_present_hand_over(p);
      dk_present_show(p);
      fe_present(1);
   }
   CHECK(sets > 0);
   /* the frontend stuck on a frame (its index never coming around): the
    * images run out, and a frame finds none rather than waiting */
   for (i = 0; i < DK_PRESENT_SLOTS + 2; i++)
   {
      t = dk_present_target(p, 64, 32);
      if (!t)
         break;
      dk_present_hand_over(p);
      dk_present_show(p);
      s_fe.index = (s_fe.index + 1) % s_fe.frames;
      /* never back to the index of what it shows */
      s_fe.frames = 64;
   }
   CHECK(i <= DK_PRESENT_SLOTS + 1);
   /* a frontend of one frame, the index never moving: what it shows is
    * never handed out again, however often it waited the index */
   dk_present_free(p);
   memset(&s_fe, 0, sizeof(s_fe));
   s_fe.frames = 1;
   p = dk_present_new(&iface, d);
   first = dk_present_target(p, 64, 32);
   dk_present_hand_over(p);
   dk_present_show(p);
   CHECK(s_fe.shown == &first->image);
   for (i = 0; i < 3; i++)
      dk_present_show(p);
   for (i = 0; i < DK_PRESENT_SLOTS - 1; i++)
   {
      t = dk_present_target(p, 64, 32);
      CHECK(t != NULL && t != first);
      dk_present_hand_over(p);
   }
   s_fe.frames = 2;
   dk_present_withdraw(p);
   CHECK(s_fe.shown == NULL && s_fe.waits == 1);
   dk_present_free(p);
   dk_device_free(d);
}

/* Drawing, uploads, copies and blits by turns, over many lists with the GPU
 * behind: each ordered after the others, and nothing written that it reads */
static void test_order(void)
{
   static const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
   static unsigned char texels[16 * 4 * 16];
   dk_device *d;
   dk_buffers b;
   dk_texture t, u, bc;
   dk_readbacks rbs;
   dk_readback rb;
   uint32_t pitch;
   unsigned i;

   mock_reset();
   d = make_device();
   if (!d)
      return;
   CHECK(dk_buffers_init(&b, d, 1 << 16, 4096, 4 * DK_INDEX_GRANULE));
   CHECK(dk_readbacks_init(d, &rbs, 1 << 16));
   CHECK(dk_texture_make(d, &t, DK_DIM_2D, DkImageFormat_RGBA8_Unorm, 16, 16, 1, 1));
   CHECK(dk_texture_make(d, &u, DK_DIM_2D, DkImageFormat_RGBA8_Unorm, 16, 16, 1, 1));
   CHECK(dk_texture_make(d, &bc, DK_DIM_2D, DkImageFormat_RGBA_BC1, 16, 16, 1, 1));
   for (i = 0; i < 200; i++)
   {
      if (dk_device_should_submit(d))
         dk_device_submit(d);
      dk_texture_clear_color(d, &t, 0, 0, black);
      dk_texture_upload(d, &u, 0, 0, texels, 16 * 4, sizeof(texels));
      CHECK(g_mock.last_row_length == 16 * 4);
      if (i % 3 == 0)
         dk_buffers_upload(&b, texels, 256, 0);
      if (i % 5 == 0)
         dk_texture_blit(d, &u, 0, 0, 16, 16, &t, 0, 0, 16, 16, true);
      if (i % 7 == 0)
         dk_texture_copy(d, &t, 0, 0, 0, 0, &u, 0, 0, 0, 0, 16, 16);
      dk_device_order_draw(d);
   }
   /* a row of blocks, four texels high, in octets */
   CHECK(dk_texture_upload(d, &bc, 0, 0, texels, 4 * 8, 4 * 4 * 8) && g_mock.last_row_length == 4 * 8);
   dk_texture_clear_color(d, &t, 0, 0, black);
   CHECK(dk_readback_start(d, &rbs, &rb, &t, 0, 0));
   CHECK(dk_readback_data(d, &rbs, &rb, &pitch, true) != NULL);
   dk_readback_release(d, &rbs, &rb);
   CHECK(g_mock.ops[OP_SUBMIT] > 4);
   CHECK(!g_mock.unordered);
   CHECK(!g_mock.overwrites);
   /* deko3d loses what a list's barriers take past a kilobyte, 16 octets an
    * entry and two entries a barrier */
   CHECK(g_mock.most_barriers <= 30);
   dk_texture_free(d, &t);
   dk_texture_free(d, &u);
   dk_texture_free(d, &bc);
   dk_readbacks_free(&rbs);
   dk_buffers_free(&b);
   dk_device_free(d);
   CHECK(!g_mock.blocks);
}

static void test_dksh(void)
{
   unsigned char m[1024];
   dk_dksh out;
   uint32_t w;
   memset(m, 0, sizeof(m));
#define PUT(at, v) do { w = (v); memcpy(m + (at), &w, 4); } while (0)
   PUT(0, DK_DKSH_MAGIC);
   PUT(4, 24);
   PUT(8, 256);
   PUT(12, 512);
   PUT(16, 24);
   PUT(20, 1);
   PUT(24, DK_DKSH_FRAGMENT);
   PUT(32, 12);
   PUT(44, 0);
   CHECK(dk_dksh_read(m, 768, &out) && out.stage == DK_DKSH_FRAGMENT && out.gprs == 12);
   CHECK(out.control == m && out.control_size == 256 && out.code == m + 256 && out.code_size == 512);
   CHECK(!dk_dksh_read(m, 700, &out));
   PUT(20, 2);
   CHECK(!dk_dksh_read(m, 768, &out));
   PUT(20, 1);
   PUT(0, 0);
   CHECK(!dk_dksh_read(m, 768, &out));
#undef PUT
}

int main(void)
{
   test_glsl();
   test_format();
   test_state();
   test_device();
   test_bind();
   test_buffers();
   test_present();
   test_order();
   test_dksh();
   printf(s_fails ? "dk_layers_test: %d failure(s)\n" : "dk_layers_test: all passed\n", s_fails);
   return s_fails ? 1 : 0;
}
