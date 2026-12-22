/* The Direct3D 11 renderer and the frontend (d3d11_present.c) against a
 * frontend of the test's, as strict as version 2 of libretro_d3d11.h is:
 *  - version 2 asked for where the frontend knows the negotiation, and an
 *    interface taken only where it is version 2 with all it has;
 *  - the context: the frame handed over only with the lock held, nothing
 *    waited for with it held, the renderer's bindings forgotten where the
 *    frontend had it;
 *  - frames from a thread of their own (Cemu's GPU thread) into a texture
 *    per sync index (a mask with a gap in it), handed over, presented by
 *    the frontend's thread, which reads each frame's number back from the
 *    texture it was handed: a texture drawn into again before the frontend
 *    was done with it shows another number. The size changes halfway.
 * C89. */

#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_present.h"

static int s_fails;
#define PCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static ID3D11Device *s_pdev;
static ID3D11DeviceContext *s_pctx;

/* ---- the frontend ---- */

#define MASK 0x5u /* sync indices 0 and 2 */
static const int kFrames = 300;

static CRITICAL_SECTION s_lock;
static volatile LONG s_owner;      /* the thread holding the lock as the core, 0 none */
static int s_depth;
static volatile LONG s_frontend_used;
static volatile LONG s_violations;
static unsigned s_index;
static ID3D11Texture2D *s_handed;
static volatile LONG s_core_frame, s_handed_frame;
static HANDLE s_index_free[32];
/* the frames queued for the frontend's thread, as a threaded frontend
 * queues them: it may be a few behind */
#define JOBS 4
static HANDLE s_work, s_accepted, s_stop; /* jobs queued, places free */
static struct { ID3D11Texture2D *tex; unsigned index; LONG frame; } s_jobs[JOBS];
static unsigned s_job_in, s_job_out;
static volatile LONG s_presented, s_wrong;

static bool mock_lock(void *h)
{
   (void)h;
   EnterCriticalSection(&s_lock);
   if (s_depth++ == 0)
      s_owner = (LONG)GetCurrentThreadId();
   return InterlockedExchange(&s_frontend_used, 0) != 0;
}

static void mock_unlock(void *h)
{
   (void)h;
   if (s_owner != (LONG)GetCurrentThreadId() || s_depth <= 0)
   {
      InterlockedIncrement(&s_violations);
      return;
   }
   if (--s_depth == 0)
      s_owner = 0;
   LeaveCriticalSection(&s_lock);
}

static void mock_set_texture(void *h, ID3D11Texture2D *t)
{
   (void)h;
   if (s_owner != (LONG)GetCurrentThreadId())
      InterlockedIncrement(&s_violations); /* without the lock */
   s_handed = t;
   s_handed_frame = s_core_frame;
}

static unsigned mock_get_sync_index(void *h) { (void)h; return s_index; }
static unsigned mock_get_sync_index_mask(void *h) { (void)h; return MASK; }

static void mock_wait_sync_index(void *h)
{
   (void)h;
   if (s_owner == (LONG)GetCurrentThreadId())
   {
      InterlockedIncrement(&s_violations); /* with the lock: the frontend could never finish */
      return;
   }
   if (WaitForSingleObject(s_index_free[s_index], 10000) != WAIT_OBJECT_0)
      InterlockedIncrement(&s_violations);
}

/* video_refresh(RETRO_HW_FRAME_BUFFER_VALID): the frame to the frontend's
 * thread, then the sync index moved on */
static void mock_video_refresh(void)
{
   if (!s_handed)
   {
      InterlockedIncrement(&s_violations);
      return;
   }
   ResetEvent(s_index_free[s_index]);
   WaitForSingleObject(s_accepted, INFINITE);
   s_jobs[s_job_in % JOBS].tex = s_handed;
   s_jobs[s_job_in % JOBS].index = s_index;
   s_jobs[s_job_in % JOBS].frame = s_handed_frame;
   s_job_in++;
   s_handed = NULL;
   ReleaseSemaphore(s_work, 1, NULL);
   s_index = s_index == 0 ? 2 : 0;
}

/* The frontend's thread: each frame's top-left texel read back, under the
 * lock, after a while */
static DWORD WINAPI frontend_thread(void *arg)
{
   D3D11_TEXTURE2D_DESC sd;
   ID3D11Texture2D *staging = NULL;
   HANDLE wait[2];
   (void)arg;
   memset(&sd, 0, sizeof(sd));
   sd.Width = sd.Height = 1;
   sd.MipLevels = sd.ArraySize = 1;
   sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
   sd.SampleDesc.Count = 1;
   sd.Usage = D3D11_USAGE_STAGING;
   sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
   ID3D11Device_CreateTexture2D(s_pdev, &sd, NULL, &staging);
   wait[0] = s_work;
   wait[1] = s_stop;
   for (;;)
   {
      D3D11_BOX box;
      D3D11_MAPPED_SUBRESOURCE m;
      ID3D11Texture2D *tex;
      unsigned index;
      LONG frame;
      if (WaitForMultipleObjects(2, wait, FALSE, INFINITE) != WAIT_OBJECT_0)
         break;
      tex = s_jobs[s_job_out % JOBS].tex;
      index = s_jobs[s_job_out % JOBS].index;
      frame = s_jobs[s_job_out % JOBS].frame;
      s_job_out++;
      ReleaseSemaphore(s_accepted, 1, NULL);
      /* presenting a while later, now and then much later: the core is on
       * with its next frames, and must not draw into this one's texture */
      Sleep(frame % 10 == 0 ? 30 : 1);
      EnterCriticalSection(&s_lock);
      {
         D3D11_TEXTURE2D_DESC td;
         ID3D11Texture2D_GetDesc(tex, &td);
         /* made anew at the size the frame was drawn at */
         if (td.Width != (frame < kFrames / 2 ? 32u : 48u) || td.Height != (frame < kFrames / 2 ? 16u : 24u))
            InterlockedIncrement(&s_wrong);
      }
      box.left = box.top = box.front = 0;
      box.right = box.bottom = box.back = 1;
      ID3D11DeviceContext_CopySubresourceRegion(s_pctx, (ID3D11Resource *)staging, 0, 0, 0, 0,
            (ID3D11Resource *)tex, 0, &box);
      if (SUCCEEDED(ID3D11DeviceContext_Map(s_pctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &m)))
      {
         if (((const unsigned char *)m.pData)[0] != (unsigned char)(frame & 0xFF))
            InterlockedIncrement(&s_wrong);
         ID3D11DeviceContext_Unmap(s_pctx, (ID3D11Resource *)staging, 0);
      }
      s_frontend_used = 1;
      LeaveCriticalSection(&s_lock);
      InterlockedIncrement(&s_presented);
      SetEvent(s_index_free[index]);
   }
   if (staging)
      ID3D11Texture2D_Release(staging);
   return 0;
}

static struct retro_hw_render_interface_d3d11 s_iface;

/* ---- the environment ---- */

static int s_env_mode; /* 0 negotiation unknown, 1 version 0, 2 known; 3 hands out version 1 */
static struct retro_hw_render_context_negotiation_interface_d3d11 *s_env_set;
static struct retro_hw_render_interface_d3d11 s_v1;

static bool mock_environ(unsigned cmd, void *data)
{
   switch (cmd)
   {
      case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT:
      {
         struct retro_hw_render_context_negotiation_interface *p = (struct retro_hw_render_context_negotiation_interface *)data;
         if (s_env_mode == 0)
            return false;
         p->interface_version = s_env_mode == 1 ? 0 : 1;
         return true;
      }
      case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE:
         s_env_set = (struct retro_hw_render_context_negotiation_interface_d3d11 *)data;
         return true;
      case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE:
         *(const struct retro_hw_render_interface **)data =
               (const struct retro_hw_render_interface *)(s_env_mode == 3 ? &s_v1 : &s_iface);
         return true;
      default:
         return false;
   }
}

/* ---- the core: Cemu's GPU thread ---- */

static d3d11_present *s_present;
static d3d11_device *s_dl;
static HANDLE s_grant, s_ready;
static volatile LONG s_forgot, s_lock_said_used, s_epoch_wrong;

static DWORD WINAPI gpu_thread(void *arg)
{
   int f;
   (void)arg;
   for (f = 1; f <= kFrames; f++)
   {
      const uint32_t w = f < kFrames / 2 ? 32 : 48, h = f < kFrames / 2 ? 16 : 24;
      d3d11_texture *t;
      uint32_t epoch;
      bool had;
      float colour[4];
      WaitForSingleObject(s_grant, INFINITE);
      t = d3d11_present_target(s_present, w, h, DXGI_FORMAT_R8G8B8A8_UNORM);
      if (!t)
      {
         InterlockedIncrement(&s_violations);
         SetEvent(s_ready);
         continue;
      }
      epoch = d3d11_device_bindings_epoch(s_dl);
      had = d3d11_present_lock(s_present);
      if (had)
         InterlockedIncrement(&s_lock_said_used);
      if ((d3d11_device_bindings_epoch(s_dl) != epoch) != had)
         InterlockedIncrement(&s_epoch_wrong);
      colour[0] = (float)(f & 0xFF) / 255.0f;
      colour[1] = colour[2] = colour[3] = 1.0f;
      ID3D11DeviceContext1_ClearRenderTargetView(d3d11_device_context(s_dl),
            d3d11_texture_rtv(s_dl, t, 0, 0, 1), colour);
      s_core_frame = f;
      if (!d3d11_present_hand_over(s_present))
         InterlockedIncrement(&s_violations);
      d3d11_present_unlock(s_present);
      SetEvent(s_ready);
   }
   return 0;
}

int d3d11_present_tests(ID3D11Device *dev, ID3D11DeviceContext *ctx, d3d11_device *d);
int d3d11_present_tests(ID3D11Device *dev, ID3D11DeviceContext *ctx, d3d11_device *d)
{
   struct retro_hw_render_context_negotiation_interface_d3d11 neg;
   HANDLE threads[2];
   d3d11_texture *a, *b;
   D3D11_TEXTURE2D_DESC desc;
   unsigned i;
   int f;
   s_pdev = dev;
   s_pctx = ctx;
   s_dl = d;
   InitializeCriticalSection(&s_lock);
   for (i = 0; i < 32; i++)
      s_index_free[i] = CreateEventA(NULL, TRUE, TRUE, NULL);
   s_work = CreateSemaphoreA(NULL, 0, JOBS, NULL);
   s_accepted = CreateSemaphoreA(NULL, JOBS, JOBS, NULL);
   s_stop = CreateEventA(NULL, TRUE, FALSE, NULL);
   s_grant = CreateEventA(NULL, FALSE, FALSE, NULL);
   s_ready = CreateEventA(NULL, FALSE, FALSE, NULL);

   memset(&s_iface, 0, sizeof(s_iface));
   s_iface.interface_type = RETRO_HW_RENDER_INTERFACE_D3D11;
   s_iface.interface_version = RETRO_HW_RENDER_INTERFACE_D3D11_VERSION_2;
   s_iface.device = dev;
   s_iface.context = ctx;
   s_iface.lock_context = mock_lock;
   s_iface.unlock_context = mock_unlock;
   s_iface.set_texture = mock_set_texture;
   s_iface.get_sync_index = mock_get_sync_index;
   s_iface.get_sync_index_mask = mock_get_sync_index_mask;
   s_iface.wait_sync_index = mock_wait_sync_index;
   s_v1 = s_iface;
   s_v1.interface_version = RETRO_HW_RENDER_INTERFACE_D3D11_VERSION;

   /* the negotiation and the interface */
   s_env_mode = 0;
   PCHECK(!d3d11_present_negotiate(mock_environ, &neg));
   s_env_mode = 1;
   PCHECK(!d3d11_present_negotiate(mock_environ, &neg));
   s_env_mode = 2;
   s_env_set = NULL;
   PCHECK(d3d11_present_negotiate(mock_environ, &neg) && s_env_set == &neg);
   PCHECK(neg.interface_type == RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_D3D11
         && neg.max_render_interface_version == RETRO_HW_RENDER_INTERFACE_D3D11_VERSION_2);
   PCHECK(d3d11_present_interface(mock_environ) == &s_iface);
   s_env_mode = 3;
   PCHECK(d3d11_present_interface(mock_environ) == NULL);
   s_env_mode = 2;
   s_iface.wait_sync_index = NULL;
   PCHECK(d3d11_present_interface(mock_environ) == NULL);
   s_iface.wait_sync_index = mock_wait_sync_index;

   s_present = d3d11_present_new(&s_iface, d);
   PCHECK(s_present != NULL);
   if (!s_present)
      return s_fails;
   /* the rules, on this thread */
   PCHECK(!d3d11_present_hand_over(s_present)); /* no lock, no target */
   d3d11_present_lock(s_present);
   PCHECK(d3d11_present_held(s_present) == 1);
   PCHECK(d3d11_present_target(s_present, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM) == NULL); /* would wait with the lock */
   PCHECK(!d3d11_present_hand_over(s_present)); /* no target */
   d3d11_present_unlock(s_present);
   PCHECK(d3d11_present_held(s_present) == 0);
   a = d3d11_present_target(s_present, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
   PCHECK(a != NULL && !d3d11_present_hand_over(s_present));
   s_index = 2;
   b = d3d11_present_target(s_present, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
   PCHECK(b != NULL && a != b && a->resource != b->resource);
   if (b)
   {
      /* made in its own format: the frontend views it in that */
      ID3D11Texture2D_GetDesc((ID3D11Texture2D *)b->resource, &desc);
      PCHECK(desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM && (desc.BindFlags & D3D11_BIND_SHADER_RESOURCE));
   }
   s_index = 1; /* not in the mask */
   PCHECK(d3d11_present_target(s_present, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM) == NULL);
   s_index = 0;
   {
      struct retro_hw_render_interface_d3d11 other = s_iface;
      other.device = NULL;
      PCHECK(!d3d11_present_set_interface(s_present, &other));
      PCHECK(d3d11_present_set_interface(s_present, &s_iface));
   }
   PCHECK(s_violations == 0);

   /* frames: the GPU thread, the frontend's, and this one as retro_run */
   s_violations = 0;
   threads[0] = CreateThread(NULL, 0, frontend_thread, NULL, 0, NULL);
   threads[1] = CreateThread(NULL, 0, gpu_thread, NULL, 0, NULL);
   for (f = 1; f <= kFrames; f++)
   {
      SetEvent(s_grant);
      if (WaitForSingleObject(s_ready, 10000) != WAIT_OBJECT_0)
      {
         printf("FAIL: frame %d never came\n", f);
         s_fails++;
         break;
      }
      mock_video_refresh();
   }
   WaitForSingleObject(threads[1], 10000);
   /* the last frame presented before the frontend stops */
   for (i = 0; i < 32; i++)
      if (MASK & (1u << i))
         WaitForSingleObject(s_index_free[i], 10000);
   SetEvent(s_stop);
   WaitForSingleObject(threads[0], 10000);
   CloseHandle(threads[0]);
   CloseHandle(threads[1]);
   printf("d3d11: %ld frames presented from the frontend's thread, %ld showing another frame, %ld times the "
         "frontend had the context in between, %ld rules broken\n",
         (long)s_presented, (long)s_wrong, (long)s_lock_said_used, (long)s_violations);
   PCHECK(s_presented == kFrames && s_wrong == 0 && s_violations == 0 && s_epoch_wrong == 0);
   PCHECK(s_lock_said_used > 0);
   /* a frame handed over and never presented: withdrawn as it goes */
   {
      d3d11_texture *t = d3d11_present_target(s_present, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
      d3d11_present_lock(s_present);
      PCHECK(t != NULL && d3d11_present_hand_over(s_present) && s_handed != NULL);
      d3d11_present_unlock(s_present);
   }
   d3d11_present_free(s_present);
   PCHECK(s_handed == NULL && s_violations == 0);
   for (i = 0; i < 32; i++)
      CloseHandle(s_index_free[i]);
   CloseHandle(s_work);
   CloseHandle(s_accepted);
   CloseHandle(s_stop);
   CloseHandle(s_grant);
   CloseHandle(s_ready);
   DeleteCriticalSection(&s_lock);
   return s_fails;
}
