/* A Wii U program the renderers are compared on (test/title_frames): the
 * same frame every frame on the TV, four scenes in its quarters, each what
 * a title's draws are made of.
 *  - top left: a triangle of three colours (attributes, a varying
 *    interpolated across it);
 *  - top right: an 8 x 8 checker texture sampled by its nearest texel over
 *    the quarter, through a sampler;
 *  - bottom left: a near green square drawn before a far red one over it,
 *    the depth test keeping the green where they overlap, and a blue
 *    square half seen through over the right of both (blending);
 *  - bottom right: four squares of one draw, indexed, instanced, placed and
 *    coloured by the instance (a uniform block, gl_InstanceID).
 * The gamepad's screen is cleared alone. The shaders are CafeGLSL's
 * (shaders.h, made of the .vert and .frag beside this by make_shaders.sh).
 * C99, as wut's headers are. */

#include <coreinit/memdefaultheap.h>
#include <gx2/clear.h>
#include <gx2/draw.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/state.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <gx2/utils.h>
#include <whb/gfx.h>
#include <whb/proc.h>
#include <string.h>

#include "shaders.h"

static void *upload(const void *data, uint32_t size, GX2InvalidateMode mode)
{
   void *p = MEMAllocFromDefaultHeapEx((size + 255u) & ~255u, 256);
   if (!p)
      return NULL;
   memcpy(p, data, size);
   GX2Invalidate(mode, p, size);
   return p;
}

/* a float as GX2 reads a uniform block: little endian */
static uint32_t le_float(float f)
{
   uint32_t u;
   memcpy(&u, &f, 4);
   return (u >> 24) | ((u >> 8) & 0xFF00u) | ((u << 8) & 0xFF0000u) | (u << 24);
}

static void quarter(const GX2ColorBuffer *cb, unsigned q)
{
   const uint32_t w = cb->surface.width / 2, h = cb->surface.height / 2;
   const uint32_t x = (q & 1) ? w : 0, y = (q & 2) ? h : 0;
   GX2SetViewport((float)x, (float)y, (float)w, (float)h, 0.0f, 1.0f);
   GX2SetScissor(x, y, w, h);
}

int main(int argc, char **argv)
{
   /* x, y, z, then r, g, b, a: the triangle; the green square near, the
    * red one far over it, the blue one half seen through */
   static const float tri[3 * 7] = {
      -0.8f, -0.8f, 0.5f, 1.f, 0.f, 0.f, 1.f,
       0.8f, -0.8f, 0.5f, 0.f, 1.f, 0.f, 1.f,
       0.0f,  0.8f, 0.5f, 0.f, 0.f, 1.f, 1.f };
   static const float squares[12 * 7] = {
      -0.8f, -0.8f, 0.2f, 0.f, 1.f, 0.f, 1.f,
       0.2f, -0.8f, 0.2f, 0.f, 1.f, 0.f, 1.f,
       0.2f,  0.2f, 0.2f, 0.f, 1.f, 0.f, 1.f,
      -0.8f,  0.2f, 0.2f, 0.f, 1.f, 0.f, 1.f,
      -0.2f, -0.2f, 0.8f, 1.f, 0.f, 0.f, 1.f,
       0.8f, -0.2f, 0.8f, 1.f, 0.f, 0.f, 1.f,
       0.8f,  0.8f, 0.8f, 1.f, 0.f, 0.f, 1.f,
      -0.2f,  0.8f, 0.8f, 1.f, 0.f, 0.f, 1.f,
       0.4f, -0.9f, 0.1f, 0.f, 0.f, 1.f, .5f,
       0.9f, -0.9f, 0.1f, 0.f, 0.f, 1.f, .5f,
       0.9f,  0.9f, 0.1f, 0.f, 0.f, 1.f, .5f,
       0.4f,  0.9f, 0.1f, 0.f, 0.f, 1.f, .5f };
   static const float quad[4 * 4] = {
      -0.8f, -0.8f, 0.f, 1.f,
       0.8f, -0.8f, 1.f, 1.f,
       0.8f,  0.8f, 1.f, 0.f,
      -0.8f,  0.8f, 0.f, 0.f };
   static const float small[4 * 2] = {
      -0.1f, -0.1f, 0.1f, -0.1f, 0.1f, 0.1f, -0.1f, 0.1f };
   static const uint16_t small_index[6] = { 0, 1, 2, 0, 2, 3 };
   WHBGfxShaderGroup colour, texture, instanced;
   GX2Texture tex;
   GX2Sampler sampler;
   void *tri_vb, *sq_vb, *quad_vb, *small_vb, *small_ib, *placement;
   uint32_t ub[8];
   uint8_t *texels;
   unsigned x, y;
   (void)argc;
   (void)argv;

   WHBProcInit();
   WHBGfxInit();
   memset(&colour, 0, sizeof(colour));
   memset(&texture, 0, sizeof(texture));
   memset(&instanced, 0, sizeof(instanced));
   WHBGfxLoadGFDShaderGroup(&colour, 0, s_colour_gsh);
   WHBGfxInitShaderAttribute(&colour, "aPos", 0, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32_32);
   WHBGfxInitShaderAttribute(&colour, "aColour", 0, 12, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32);
   WHBGfxInitFetchShader(&colour);
   WHBGfxLoadGFDShaderGroup(&texture, 0, s_texture_gsh);
   WHBGfxInitShaderAttribute(&texture, "aPos", 0, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32);
   WHBGfxInitShaderAttribute(&texture, "aUv", 0, 8, GX2_ATTRIB_FORMAT_FLOAT_32_32);
   WHBGfxInitFetchShader(&texture);
   WHBGfxLoadGFDShaderGroup(&instanced, 0, s_instanced_gsh);
   WHBGfxInitShaderAttribute(&instanced, "aPos", 0, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32);
   WHBGfxInitFetchShader(&instanced);

   tri_vb = upload(tri, sizeof(tri), GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER);
   sq_vb = upload(squares, sizeof(squares), GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER);
   quad_vb = upload(quad, sizeof(quad), GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER);
   small_vb = upload(small, sizeof(small), GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER);
   small_ib = upload(small_index, sizeof(small_index), GX2_INVALIDATE_MODE_CPU);
   /* uOrigin, uStep */
   ub[0] = le_float(-0.6f);
   ub[1] = le_float(0.f);
   ub[2] = ub[3] = le_float(0.f);
   ub[4] = le_float(0.4f);
   ub[5] = ub[6] = ub[7] = le_float(0.f);
   placement = upload(ub, sizeof(ub), (GX2InvalidateMode)(GX2_INVALIDATE_MODE_CPU | GX2_INVALIDATE_MODE_UNIFORM_BLOCK));

   /* the checker: white and black texels, the top left white */
   memset(&tex, 0, sizeof(tex));
   tex.surface.width = 8;
   tex.surface.height = 8;
   tex.surface.depth = 1;
   tex.surface.mipLevels = 1;
   tex.surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
   tex.surface.aa = GX2_AA_MODE1X;
   tex.surface.use = GX2_SURFACE_USE_TEXTURE;
   tex.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
   tex.surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
   tex.viewNumSlices = 1;
   tex.viewNumMips = 1;
   tex.compMap = GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_G, GX2_SQ_SEL_B, GX2_SQ_SEL_A);
   GX2CalcSurfaceSizeAndAlignment(&tex.surface);
   GX2InitTextureRegs(&tex);
   texels = (uint8_t *)MEMAllocFromDefaultHeapEx(tex.surface.imageSize, tex.surface.alignment);
   tex.surface.image = texels;
   for (y = 0; texels && y < 8; y++)
      for (x = 0; x < 8; x++)
      {
         uint8_t *t = texels + (y * tex.surface.pitch + x) * 4;
         t[0] = t[1] = t[2] = ((x ^ y) & 1) ? 0 : 255;
         t[3] = 255;
      }
   if (texels)
      GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, texels, tex.surface.imageSize);
   GX2InitSampler(&sampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_POINT);

   while (WHBProcIsRunning())
   {
      GX2ColorBuffer *cb = WHBGfxGetTVColourBuffer();
      WHBGfxBeginRender();
      WHBGfxBeginRenderTV();
      WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
      GX2SetColorControl(GX2_LOGIC_OP_COPY, 0, FALSE, TRUE);
      GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
      GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);

      /* the triangle */
      quarter(cb, 0);
      GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
      GX2SetFetchShader(&colour.fetchShader);
      GX2SetVertexShader(colour.vertexShader);
      GX2SetPixelShader(colour.pixelShader);
      GX2SetAttribBuffer(0, sizeof(tri), 7 * 4, tri_vb);
      GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 3, 0, 1);

      /* the checker */
      quarter(cb, 1);
      GX2SetFetchShader(&texture.fetchShader);
      GX2SetVertexShader(texture.vertexShader);
      GX2SetPixelShader(texture.pixelShader);
      GX2SetAttribBuffer(0, sizeof(quad), 4 * 4, quad_vb);
      GX2SetPixelTexture(&tex, texture.pixelShader->samplerVars[0].location);
      GX2SetPixelSampler(&sampler, texture.pixelShader->samplerVars[0].location);
      GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 4, 0, 1);

      /* depth and blending */
      quarter(cb, 2);
      GX2SetFetchShader(&colour.fetchShader);
      GX2SetVertexShader(colour.vertexShader);
      GX2SetPixelShader(colour.pixelShader);
      GX2SetAttribBuffer(0, sizeof(squares), 7 * 4, sq_vb);
      GX2SetDepthOnlyControl(TRUE, TRUE, GX2_COMPARE_FUNC_LESS);
      GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 8, 0, 1);
      GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
      GX2SetColorControl(GX2_LOGIC_OP_COPY, 1, FALSE, TRUE);
      GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_INV_SRC_ALPHA,
            GX2_BLEND_COMBINE_MODE_ADD, TRUE, GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
      GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 4, 8, 1);
      GX2SetColorControl(GX2_LOGIC_OP_COPY, 0, FALSE, TRUE);

      /* the instances */
      quarter(cb, 3);
      GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_BLOCK);
      GX2SetFetchShader(&instanced.fetchShader);
      GX2SetVertexShader(instanced.vertexShader);
      GX2SetPixelShader(instanced.pixelShader);
      GX2SetVertexUniformBlock(instanced.vertexShader->uniformBlocks[0].offset, sizeof(ub), placement);
      GX2SetAttribBuffer(0, sizeof(small), 2 * 4, small_vb);
      GX2DrawIndexedEx(GX2_PRIMITIVE_MODE_TRIANGLES, 6, GX2_INDEX_TYPE_U16, small_ib, 0, 4);

      WHBGfxFinishRenderTV();
      WHBGfxBeginRenderDRC();
      WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
      WHBGfxFinishRenderDRC();
      WHBGfxFinishRender();
   }
   WHBGfxShutdown();
   WHBProcShutdown();
   return 0;
}
