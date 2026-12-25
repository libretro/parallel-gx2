/* What the deko3d renderer binds for a draw (dk_bind.h). C89. */

#include <string.h>

#include "dk_bind.h"

static const DkStage s_stages[DK_BIND_STAGES] = { DkStage_Vertex, DkStage_Fragment, DkStage_Geometry };
/* depth 0 to 1, its members by place (deko3d's names for the depth range
 * are macros on some compilers) */
static const DkViewport s_viewport = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };

void dk_bind_init(dk_binds *b, dk_device *d)
{
   memset(b, 0, sizeof(*b));
   b->d = d;
   b->fresh = true;
   b->want.point_size = 1.0f;
   b->want.viewport = s_viewport;
   dkRasterizerStateDefaults(&b->want.raster);
   dkColorStateDefaults(&b->want.color);
   dkColorWriteStateDefaults(&b->want.write);
   dkDepthStencilStateDefaults(&b->want.depth_stencil);
}

void dk_bind_shader(dk_binds *b, enum dk_bind_stage stage, const DkShader *shader)
{
   b->want.shaders[stage] = shader;
}

void dk_bind_texture(dk_binds *b, enum dk_bind_stage stage, unsigned slot, DkResHandle handle)
{
   if (slot < DK_BIND_TEXTURES)
      b->want.textures[stage][slot] = handle;
}

void dk_bind_storage(dk_binds *b, enum dk_bind_stage stage, unsigned slot, DkGpuAddr addr, uint32_t size)
{
   if (slot >= DK_BIND_STORAGE)
      return;
   b->want.storage[stage][slot].addr = addr;
   b->want.storage[stage][slot].size = size;
}

void dk_bind_uniform(dk_binds *b, enum dk_bind_stage stage, unsigned slot, DkGpuAddr addr, uint32_t size)
{
   if (slot >= DK_BIND_UNIFORMS)
      return;
   b->want.uniforms[stage][slot].addr = addr;
   b->want.uniforms[stage][slot].size = size;
}

void dk_bind_clear_resources(dk_binds *b)
{
   memset(b->want.textures, 0, sizeof(b->want.textures));
   memset(b->want.storage, 0, sizeof(b->want.storage));
   memset(b->want.uniforms, 0, sizeof(b->want.uniforms));
}

void dk_bind_vertex_buffer(dk_binds *b, unsigned slot, DkGpuAddr addr, uint32_t size)
{
   if (slot >= DK_BIND_VERTEX_BUFFERS)
      return;
   b->want.vertex[slot].addr = addr;
   b->want.vertex[slot].size = size;
}

void dk_bind_vertex_layout(dk_binds *b, const DkVtxBufferState *buffers, uint32_t count,
      const DkVtxAttribState *attribs, uint32_t attrib_count)
{
   if (count > DK_BIND_VERTEX_BUFFERS)
      count = DK_BIND_VERTEX_BUFFERS;
   if (attrib_count > DK_BIND_ATTRIBS)
      attrib_count = DK_BIND_ATTRIBS;
   memset(b->want.vertex_state, 0, sizeof(b->want.vertex_state));
   memset(b->want.attribs, 0, sizeof(b->want.attribs));
   if (count)
      memcpy(b->want.vertex_state, buffers, count * sizeof(*buffers));
   if (attrib_count)
      memcpy(b->want.attribs, attribs, attrib_count * sizeof(*attribs));
   b->want.vertex_count = count;
   b->want.attrib_count = attrib_count;
}

void dk_bind_index_buffer(dk_binds *b, DkIdxFormat format, DkGpuAddr addr)
{
   b->want.index_format = format;
   b->want.index = addr;
}

void dk_bind_targets(dk_binds *b, const DkImageView targets[8], uint32_t mask, const DkImageView *depth)
{
   unsigned i;
   memset(b->want.targets, 0, sizeof(b->want.targets));
   memset(&b->want.depth, 0, sizeof(b->want.depth));
   b->want.target_mask = mask & 0xFF;
   for (i = 0; i < 8; i++)
      if (mask & (1u << i))
         b->want.targets[i] = targets[i];
   b->want.has_depth = depth != NULL;
   if (depth)
      b->want.depth = *depth;
}

void dk_bind_viewport(dk_binds *b, const DkViewport *viewport, const DkScissor *scissor)
{
   b->want.viewport = *viewport;
   b->want.scissor = *scissor;
}

void dk_bind_states(dk_binds *b, const DkRasterizerState *raster, const DkColorState *color,
      const DkColorWriteState *write, const DkBlendState blend[8], const DkDepthStencilState *ds)
{
   b->want.raster = *raster;
   b->want.color = *color;
   b->want.write = *write;
   memcpy(b->want.blend, blend, sizeof(b->want.blend));
   b->want.depth_stencil = *ds;
}

void dk_bind_stencil(dk_binds *b, uint8_t ref, uint8_t mask, uint8_t write_mask)
{
   b->want.stencil_ref = ref;
   b->want.stencil_mask = mask;
   b->want.stencil_write = write_mask;
}

void dk_bind_blend_constant(dk_binds *b, const float rgba[4])
{
   memcpy(b->want.blend_const, rgba, sizeof(b->want.blend_const));
}

void dk_bind_depth_bias(dk_binds *b, float constant, float slope, float clamp)
{
   b->want.bias_constant = constant;
   b->want.bias_slope = slope;
   b->want.bias_clamp = clamp;
}

void dk_bind_point_size(dk_binds *b, float size)
{
   b->want.point_size = size;
}

void dk_bind_restart(dk_binds *b, bool enable, uint32_t index)
{
   b->want.restart = enable;
   b->want.restart_index = enable ? index : 0;
}

#define DIFFERS(field) (all || memcmp(&w->field, &h->field, sizeof(w->field)) != 0)
#define TAKE(field) memcpy(&h->field, &w->field, sizeof(w->field))

/* the count of a stage's slots up to its last one set */
static uint32_t used_handles(const DkResHandle *h, uint32_t n)
{
   while (n && !h[n - 1])
      n--;
   return n;
}

static uint32_t used_buffers(const DkBufExtents *e, uint32_t n)
{
   while (n && !e[n - 1].addr)
      n--;
   return n;
}

#ifndef __SWITCH2__
/* deko3d (0.5.0 and before) gives the GPU the colour's destination factor
 * for the alpha as well (dkCmdBufBindBlendStates, gpu_3d_state.cpp). Where
 * they differ the register is written again: the 3D engine's
 * IndependentBlend[target].FuncAlphaDst. A deko3d that has it right is given
 * what it wrote already. */
static void fix_alpha_factor(DkCmdBuf cmd, uint32_t target, const DkBlendState *blend)
{
   const uint32_t factor = (uint32_t)blend->dstAlphaBlendFactor;
   uint32_t words[2];
   if (blend->dstAlphaBlendFactor == blend->dstColorBlendFactor)
      return;
   words[0] = (1u << 29) | (1u << 16) | (0x780u + 8u * target + 6u);
   words[1] = (factor & 0x1fu) | ((factor & 0x20u) ? 0xc000u : 0u);
   dkCmdBufReplayCmds(cmd, words, 2);
}
#endif

unsigned dk_bind_flush(dk_binds *b)
{
   dk_bind_state *w = &b->want, *h = &b->have;
   const bool all = b->fresh || b->epoch != dk_device_epoch(b->d);
   DkCmdBuf cmd = dk_device_cmd(b->d);
   unsigned groups = 0, s;

   if (DIFFERS(shaders))
   {
      const DkShader *list[DK_BIND_STAGES];
      uint32_t n = 0, mask = DkStageFlag_GraphicsMask;
      for (s = 0; s < DK_BIND_STAGES; s++)
         if (w->shaders[s])
            list[n++] = w->shaders[s];
      /* the stages not listed are unbound */
      dkCmdBufBindShaders(cmd, mask, list, n);
      TAKE(shaders);
      groups++;
   }
   for (s = 0; s < DK_BIND_STAGES; s++)
   {
      if (all || memcmp(w->textures[s], h->textures[s], sizeof(w->textures[s])) != 0)
      {
         uint32_t n = used_handles(w->textures[s], DK_BIND_TEXTURES);
         uint32_t had = used_handles(h->textures[s], DK_BIND_TEXTURES);
         if (n < had)
            n = had;
         if (n)
            dkCmdBufBindTextures(cmd, s_stages[s], 0, w->textures[s], n);
         memcpy(h->textures[s], w->textures[s], sizeof(w->textures[s]));
         groups++;
      }
      if (all || memcmp(w->storage[s], h->storage[s], sizeof(w->storage[s])) != 0)
      {
         uint32_t n = used_buffers(w->storage[s], DK_BIND_STORAGE);
         uint32_t had = used_buffers(h->storage[s], DK_BIND_STORAGE);
         if (n < had)
            n = had;
         if (n)
            dkCmdBufBindStorageBuffers(cmd, s_stages[s], 0, w->storage[s], n);
         memcpy(h->storage[s], w->storage[s], sizeof(w->storage[s]));
         groups++;
      }
      if (all || memcmp(w->uniforms[s], h->uniforms[s], sizeof(w->uniforms[s])) != 0)
      {
         uint32_t n = used_buffers(w->uniforms[s], DK_BIND_UNIFORMS);
         uint32_t had = used_buffers(h->uniforms[s], DK_BIND_UNIFORMS);
         if (n < had)
            n = had;
         if (n)
            dkCmdBufBindUniformBuffers(cmd, s_stages[s], 0, w->uniforms[s], n);
         memcpy(h->uniforms[s], w->uniforms[s], sizeof(w->uniforms[s]));
         groups++;
      }
   }
   if (DIFFERS(vertex))
   {
      uint32_t n = used_buffers(w->vertex, DK_BIND_VERTEX_BUFFERS);
      uint32_t had = used_buffers(h->vertex, DK_BIND_VERTEX_BUFFERS);
      if (n < had)
         n = had;
      if (n)
         dkCmdBufBindVtxBuffers(cmd, 0, w->vertex, n);
      TAKE(vertex);
      groups++;
   }
   if (DIFFERS(vertex_state) || DIFFERS(attribs) || DIFFERS(vertex_count) || DIFFERS(attrib_count))
   {
      dkCmdBufBindVtxBufferState(cmd, w->vertex_state, w->vertex_count);
      dkCmdBufBindVtxAttribState(cmd, w->attribs, w->attrib_count);
      TAKE(vertex_state);
      TAKE(attribs);
      TAKE(vertex_count);
      TAKE(attrib_count);
      groups++;
   }
   if (w->index && (DIFFERS(index) || DIFFERS(index_format)))
   {
      dkCmdBufBindIdxBuffer(cmd, w->index_format, w->index);
      TAKE(index);
      TAKE(index_format);
      groups++;
   }
   if (DIFFERS(targets) || DIFFERS(target_mask) || DIFFERS(depth) || DIFFERS(has_depth))
   {
      const DkImageView *colors[8];
      uint32_t n = 0, i;
      for (i = 0; i < 8; i++)
         if (w->target_mask >> i)
            n = i + 1;
      for (i = 0; i < n; i++)
         colors[i] = (w->target_mask & (1u << i)) ? &w->targets[i] : NULL;
      dkCmdBufBindRenderTargets(cmd, colors, n, w->has_depth ? &w->depth : NULL);
      TAKE(targets);
      TAKE(target_mask);
      TAKE(depth);
      TAKE(has_depth);
      /* what is drawn next may read what was drawn before */
      dk_device_drawn(b->d);
      groups++;
   }
   if (DIFFERS(viewport) || DIFFERS(scissor))
   {
      dkCmdBufSetViewports(cmd, 0, &w->viewport, 1);
      dkCmdBufSetScissors(cmd, 0, &w->scissor, 1);
      TAKE(viewport);
      TAKE(scissor);
      groups++;
   }
   if (DIFFERS(raster))
   {
      dkCmdBufBindRasterizerState(cmd, &w->raster);
      TAKE(raster);
      groups++;
   }
   if (DIFFERS(color) || DIFFERS(write) || DIFFERS(blend))
   {
      dkCmdBufBindColorState(cmd, &w->color);
      dkCmdBufBindColorWriteState(cmd, &w->write);
      dkCmdBufBindBlendStates(cmd, 0, w->blend, 8);
#ifndef __SWITCH2__
      for (s = 0; s < 8; s++)
         fix_alpha_factor(cmd, s, &w->blend[s]);
#endif
      TAKE(color);
      TAKE(write);
      TAKE(blend);
      groups++;
   }
   if (DIFFERS(depth_stencil))
   {
      dkCmdBufBindDepthStencilState(cmd, &w->depth_stencil);
      TAKE(depth_stencil);
      groups++;
   }
   if (DIFFERS(stencil_ref) || DIFFERS(stencil_mask) || DIFFERS(stencil_write))
   {
      dkCmdBufSetStencil(cmd, DkFace_FrontAndBack, w->stencil_write, w->stencil_ref, w->stencil_mask);
      TAKE(stencil_ref);
      TAKE(stencil_mask);
      TAKE(stencil_write);
      groups++;
   }
   if (DIFFERS(blend_const))
   {
      dkCmdBufSetBlendConst(cmd, w->blend_const[0], w->blend_const[1], w->blend_const[2], w->blend_const[3]);
      TAKE(blend_const);
      groups++;
   }
   if (DIFFERS(bias_constant) || DIFFERS(bias_slope) || DIFFERS(bias_clamp))
   {
      dkCmdBufSetDepthBias(cmd, w->bias_constant, w->bias_clamp, w->bias_slope);
      TAKE(bias_constant);
      TAKE(bias_slope);
      TAKE(bias_clamp);
      groups++;
   }
   if (DIFFERS(point_size))
   {
      dkCmdBufSetPointSize(cmd, w->point_size);
      TAKE(point_size);
      groups++;
   }
   if (DIFFERS(restart) || DIFFERS(restart_index))
   {
      dkCmdBufSetPrimitiveRestart(cmd, w->restart, w->restart_index);
      TAKE(restart);
      TAKE(restart_index);
      groups++;
   }
   b->fresh = false;
   b->epoch = dk_device_epoch(b->d);
   /* the barrier after transfers, and the caches the draw's descriptors and
    * code come through */
   dk_device_order_draw(b->d);
   return groups;
}
