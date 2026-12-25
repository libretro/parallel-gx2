/* A deko3d for the host (dk_mock.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "dk_mock.h"

mock_state g_mock;

struct tag_DkDevice { int unused; };
struct tag_DkMemBlock
{
   unsigned char *raw;
   unsigned char *cpu;         /* raw, aligned to a page as deko3d's are */
   uint32_t size;
   DkGpuAddr gpu;
};
struct tag_DkQueue { int unused; };
struct tag_DkCmdBuf
{
   DkCmdBufMaker maker;
   uint32_t room;
   uint32_t chunk;             /* the size of the memory added last, */
   uint64_t reused;            /* cleared and not added to since: what was signalled then */
   unsigned barriers;
};

static struct tag_DkDevice s_device;
static struct tag_DkQueue s_queue;
static DkGpuAddr s_next_gpu = 0x100000000ull;
/* the engines given work since the last barrier that has the others wait */
static unsigned s_draws, s_copies, s_blits;

static void work(unsigned *engine)
{
   if ((engine != &s_draws && s_draws) || (engine != &s_copies && s_copies) || (engine != &s_blits && s_blits))
      g_mock.unordered++;
   *engine = 1;
}

void mock_reset(void)
{
   memset(&g_mock, 0, sizeof(g_mock));
   s_draws = s_copies = s_blits = 0;
}

DkDevice mock_device(void)
{
   return &s_device;
}

void mock_gpu_catch_up(void)
{
   g_mock.gpu_done = g_mock.signalled;
}

static uint64_t fence_value(const DkFence *f)
{
   uint64_t v;
   memcpy(&v, f, sizeof(v));
   return v;
}

DkMemBlock dkMemBlockCreate(DkMemBlockMaker const *maker)
{
   DkMemBlock b;
   /* deko3d ends the process where it cannot allocate: the storage is the core's */
   if (!maker->storage || ((uintptr_t)maker->storage & (DK_MEMBLOCK_ALIGNMENT - 1)))
      return NULL;
   b = (DkMemBlock)calloc(1, sizeof(*b));
   if (!b)
      return NULL;
   b->size = maker->size;
   if (maker->flags & DkMemBlockFlags_CpuAccessMask)
   {
      b->raw = (unsigned char *)calloc(1, maker->size + 4096);
      b->cpu = b->raw + (4096 - ((uintptr_t)b->raw & 4095));
   }
   b->gpu = s_next_gpu;
   s_next_gpu += ((uint64_t)maker->size + 0xFFFFu) & ~(uint64_t)0xFFFFu;
   g_mock.blocks++;
   return b;
}

void dkMemBlockDestroy(DkMemBlock b)
{
   if (!b)
      return;
   free(b->raw);
   free(b);
   g_mock.blocks--;
}

void *dkMemBlockGetCpuAddr(DkMemBlock b) { return b->cpu; }
DkGpuAddr dkMemBlockGetGpuAddr(DkMemBlock b) { return b->gpu; }

DkResult dkFenceWait(DkFence *f, int64_t timeout)
{
   const uint64_t v = fence_value(f);
   if (v <= g_mock.gpu_done)
      return DkResult_Success;
   if (timeout == 0)
      return DkResult_Timeout;
   g_mock.waits++;
   g_mock.gpu_done = v;
   return DkResult_Success;
}

DkQueue dkQueueCreate(DkQueueMaker const *maker) { (void)maker; return &s_queue; }
void dkQueueDestroy(DkQueue q) { (void)q; }
void dkQueueWaitIdle(DkQueue q) { (void)q; mock_gpu_catch_up(); }
void dkQueueFlush(DkQueue q) { (void)q; }
void dkQueueSubmitCommands(DkQueue q, DkCmdList l) { (void)q; (void)l; g_mock.ops[OP_SUBMIT]++; }
void dkQueueSignalFence(DkQueue q, DkFence *f, bool flush)
{
   uint64_t v = ++g_mock.signalled;
   if (s_copies || s_blits)
      g_mock.unordered++;
   (void)q;
   (void)flush;
   memset(f, 0, sizeof(*f));
   memcpy(f, &v, sizeof(v));
   g_mock.ops[OP_SIGNAL]++;
}

DkCmdBuf dkCmdBufCreate(DkCmdBufMaker const *maker)
{
   DkCmdBuf c = (DkCmdBuf)calloc(1, sizeof(*c));
   if (c)
      c->maker = *maker;
   return c;
}
void dkCmdBufDestroy(DkCmdBuf c) { free(c); }
/* each command takes 64 octets of the buffer's memory, more asked for
 * through the maker's callback as the real one does */
static void use(DkCmdBuf c)
{
   if (c->reused > g_mock.gpu_done)
      g_mock.overwrites++;
   if (c->room < 64 && c->maker.cbAddMem)
      c->maker.cbAddMem(c->maker.userData, c, 64);
   if (c->room >= 64)
      c->room -= 64;
}
void dkCmdBufAddMemory(DkCmdBuf c, DkMemBlock m, uint32_t offset, uint32_t size)
{
   (void)m;
   (void)offset;
   c->room = size;
   c->chunk = size;
   c->reused = 0;
   g_mock.cmd_memory++;
}
DkCmdList dkCmdBufFinishList(DkCmdBuf c) { (void)c; return 1; }
/* back to the start of the memory added last */
void dkCmdBufClear(DkCmdBuf c) { c->room = c->chunk; c->reused = g_mock.signalled; c->barriers = 0; }
void dkCmdBufBarrier(DkCmdBuf c, DkBarrier mode, uint32_t flags)
{
   use(c);
   if (mode == DkBarrier_Full)
      s_draws = s_copies = s_blits = 0;
   if (mode == DkBarrier_Full && ++c->barriers > g_mock.most_barriers)
      g_mock.most_barriers = c->barriers;
   g_mock.ops[OP_BARRIER]++;
   g_mock.last_barrier_mode = (int)mode;
   g_mock.last_barrier_flags = flags;
}
void dkCmdBufBindShaders(DkCmdBuf c, uint32_t mask, DkShader const *const s[], uint32_t n) { (void)mask; (void)s; (void)n; use(c); g_mock.ops[OP_BIND_SHADERS]++; }
void dkCmdBufBindUniformBuffers(DkCmdBuf c, DkStage s, uint32_t first, DkBufExtents const b[], uint32_t n) { (void)s; (void)first; (void)b; (void)n; use(c); g_mock.ops[OP_BIND_UNIFORMS]++; }
void dkCmdBufBindStorageBuffers(DkCmdBuf c, DkStage s, uint32_t first, DkBufExtents const b[], uint32_t n) { (void)s; (void)first; (void)b; use(c); g_mock.ops[OP_BIND_STORAGE]++; g_mock.last_storage_count = n; }
void dkCmdBufBindTextures(DkCmdBuf c, DkStage s, uint32_t first, DkResHandle const h[], uint32_t n)
{
   (void)s;
   (void)first;
   use(c);
   g_mock.ops[OP_BIND_TEXTURES]++;
   g_mock.last_texture_count = n;
   memcpy(g_mock.last_textures, h, n * sizeof(*h));
}
void dkCmdBufBindImageDescriptorSet(DkCmdBuf c, DkGpuAddr a, uint32_t n) { (void)a; (void)n; use(c); g_mock.ops[OP_DESCRIPTOR_SETS]++; }
void dkCmdBufBindSamplerDescriptorSet(DkCmdBuf c, DkGpuAddr a, uint32_t n) { (void)a; (void)n; use(c); }
void dkCmdBufBindRenderTargets(DkCmdBuf c, DkImageView const *const t[], uint32_t n, DkImageView const *d) { (void)t; (void)n; (void)d; use(c); g_mock.ops[OP_BIND_TARGETS]++; }
void dkCmdBufBindRasterizerState(DkCmdBuf c, DkRasterizerState const *s) { (void)s; use(c); g_mock.ops[OP_STATE]++; }
void dkCmdBufBindColorState(DkCmdBuf c, DkColorState const *s) { (void)s; use(c); g_mock.ops[OP_STATE]++; }
void dkCmdBufBindColorWriteState(DkCmdBuf c, DkColorWriteState const *s) { (void)s; use(c); }
/* with deko3d 0.5.0's fault: the alpha gets the colour's destination factor */
void dkCmdBufBindBlendStates(DkCmdBuf c, uint32_t first, DkBlendState const s[], uint32_t n)
{
   uint32_t k;
   use(c);
   for (k = 0; k < n && first + k < 8; k++)
      g_mock.alpha_dst[first + k] = s[k].dstColorBlendFactor;
}
/* the 3D engine's IndependentBlend[k].FuncAlphaDst, as deko3d writes the others */
void dkCmdBufReplayCmds(DkCmdBuf c, const uint32_t *words, uint32_t n)
{
   uint32_t k = ((words[0] & 0x1fffu) - 0x786u) / 8u;
   use(c);
   if (n == 2 && k < 8 && words[0] == (0x20010786u + 8u * k))
      g_mock.alpha_dst[k] = (DkBlendFactor)((words[1] & 0x1fu) | ((words[1] & 0xc000u) ? 0x20u : 0u));
}
void dkCmdBufBindDepthStencilState(DkCmdBuf c, DkDepthStencilState const *s) { (void)s; use(c); g_mock.ops[OP_STATE]++; }
void dkCmdBufBindVtxAttribState(DkCmdBuf c, DkVtxAttribState const a[], uint32_t n) { (void)a; (void)n; use(c); }
void dkCmdBufBindVtxBufferState(DkCmdBuf c, DkVtxBufferState const b[], uint32_t n) { (void)b; (void)n; use(c); g_mock.ops[OP_BIND_VERTEX_STATE]++; }
void dkCmdBufBindVtxBuffers(DkCmdBuf c, uint32_t first, DkBufExtents const b[], uint32_t n) { (void)first; (void)b; (void)n; use(c); g_mock.ops[OP_BIND_VERTEX]++; }
void dkCmdBufBindIdxBuffer(DkCmdBuf c, DkIdxFormat f, DkGpuAddr a) { (void)f; (void)a; use(c); g_mock.ops[OP_BIND_INDEX]++; }
void dkCmdBufSetViewports(DkCmdBuf c, uint32_t first, DkViewport const v[], uint32_t n) { (void)first; (void)v; (void)n; use(c); g_mock.ops[OP_VIEWPORT]++; }
void dkCmdBufSetScissors(DkCmdBuf c, uint32_t first, DkScissor const s[], uint32_t n) { (void)first; (void)s; (void)n; use(c); }
void dkCmdBufSetDepthBias(DkCmdBuf c, float a, float b, float d) { (void)a; (void)b; (void)d; use(c); }
void dkCmdBufSetPointSize(DkCmdBuf c, float s) { (void)s; use(c); }
void dkCmdBufSetBlendConst(DkCmdBuf c, float r, float g, float b, float a) { (void)r; (void)g; (void)b; (void)a; use(c); }
void dkCmdBufSetStencil(DkCmdBuf c, DkFace f, uint8_t m, uint8_t r, uint8_t fm) { (void)f; (void)m; (void)r; (void)fm; use(c); }
void dkCmdBufSetPrimitiveRestart(DkCmdBuf c, bool e, uint32_t i) { (void)e; (void)i; use(c); }
void dkCmdBufClearColor(DkCmdBuf c, uint32_t t, uint32_t m, const void *d) { (void)t; (void)m; (void)d; use(c); work(&s_draws); g_mock.ops[OP_CLEAR_COLOR]++; }
void dkCmdBufClearDepthStencil(DkCmdBuf c, bool cd, float dv, uint8_t sm, uint8_t sv) { (void)cd; (void)dv; (void)sm; (void)sv; use(c); work(&s_draws); g_mock.ops[OP_CLEAR_DEPTH]++; }
void dkCmdBufCopyBuffer(DkCmdBuf c, DkGpuAddr s, DkGpuAddr d, uint32_t n)
{
   use(c);
   work(&s_copies);
   g_mock.ops[OP_COPY_BUFFER]++;
   if (g_mock.copy_count < 64)
   {
      g_mock.copies[g_mock.copy_count].src = s;
      g_mock.copies[g_mock.copy_count].dst = d;
      g_mock.copies[g_mock.copy_count].size = n;
      g_mock.copy_count++;
   }
   g_mock.last_copy_src = s;
   g_mock.last_copy_dst = d;
   g_mock.last_copy_size = n;
}
void dkCmdBufCopyImage(DkCmdBuf c, DkImageView const *sv, DkImageRect const *sr, DkImageView const *dv, DkImageRect const *dr, uint32_t f) { (void)sv; (void)sr; (void)dv; (void)dr; (void)f; use(c); work(&s_copies); g_mock.ops[OP_COPY_IMAGE]++; }
void dkCmdBufBlitImage(DkCmdBuf c, DkImageView const *sv, DkImageRect const *sr, DkImageView const *dv, DkImageRect const *dr, uint32_t f, uint32_t k) { (void)sv; (void)sr; (void)dv; (void)dr; (void)f; (void)k; use(c); work(&s_blits); g_mock.ops[OP_BLIT]++; }
void dkCmdBufCopyBufferToImage(DkCmdBuf c, DkCopyBuf const *s, DkImageView const *v, DkImageRect const *r, uint32_t f) { (void)v; (void)r; (void)f; use(c); work(&s_copies); g_mock.last_row_length = s->rowLength; g_mock.ops[OP_COPY_BUFFER_TO_IMAGE]++; }
void dkCmdBufCopyImageToBuffer(DkCmdBuf c, DkImageView const *v, DkImageRect const *r, DkCopyBuf const *d, uint32_t f) { (void)v; (void)r; (void)d; (void)f; use(c); work(&s_copies); g_mock.ops[OP_COPY_IMAGE_TO_BUFFER]++; }
void dkCmdBufReportCounter(DkCmdBuf c, DkCounter t, DkGpuAddr a) { (void)t; (void)a; use(c); g_mock.ops[OP_REPORT]++; }

/* an image's layout: its texels' octets, all mips, aligned to 512 */
void dkImageLayoutInitialize(DkImageLayout *l, DkImageLayoutMaker const *m)
{
   uint64_t size = 0;
   uint32_t i;
   memset(l, 0, sizeof(*l));
   for (i = 0; i < m->mipLevels; i++)
   {
      uint64_t w = m->dimensions[0] >> i, h = m->dimensions[1] >> i;
      size += (w ? w : 1) * (h ? h : 1) * (m->dimensions[2] ? m->dimensions[2] : 1) * 16;
   }
   size = (size + 511) & ~(uint64_t)511;
   memcpy(l, &size, sizeof(size));
}
uint64_t dkImageLayoutGetSize(DkImageLayout const *l) { uint64_t s; memcpy(&s, l, sizeof(s)); return s; }
uint32_t dkImageLayoutGetAlignment(DkImageLayout const *l) { (void)l; return 512; }
void dkImageInitialize(DkImage *img, DkImageLayout const *l, DkMemBlock m, uint32_t offset)
{
   DkGpuAddr a = m->gpu + offset;
   memset(img, 0, sizeof(*img));
   memcpy(img, l, 8);
   memcpy(img->_storage + 8, &a, sizeof(a));
}
void dkImageDescriptorInitialize(DkImageDescriptor *d, DkImageView const *v, bool ls, bool ms)
{
   (void)ls;
   (void)ms;
   memset(d, 0, sizeof(*d));
   memcpy(d, &v->pImage, sizeof(v->pImage));
}
void dkSamplerDescriptorInitialize(DkSamplerDescriptor *d, DkSampler const *s)
{
   memset(d, 0, sizeof(*d));
   memcpy(d, s, sizeof(*d) < sizeof(*s) ? sizeof(*d) : sizeof(*s));
}
void dkShaderInitialize(DkShader *s, DkShaderMaker const *m)
{
   memset(s, 0, sizeof(*s));
   memcpy(s, &m->codeOffset, sizeof(m->codeOffset));
   s->_storage[8] = m->control ? 1 : 0;
}
bool dkShaderIsValid(DkShader const *s) { return s->_storage[8] != 0; }
