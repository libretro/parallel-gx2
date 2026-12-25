/* Direct3D's runtimes take the stages rslc wrote for them: every .dxbc in a
 * folder made a Direct3D 11 shader, its vertex stages an input layout too,
 * and every .dxil a Direct3D 12 pipeline - a vertex stage alone, a pixel
 * or geometry stage behind a vertex stage that writes every varying - under one root
 * signature with every register the stages use. A Direct3D 12 pipeline is
 * refused when its DXIL does not validate or its hash is not the one the
 * runtime works out, so a pass says rslc's container is sound.
 *
 * WARP, Windows' own rasterizer, unless D3D_PROBE_HARDWARE is set (another
 * implementation, as under wine). C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gfx/shaders/rslc.h>

#include "Cafe/HW/Latte/Renderer/points_gs.h"

#define MAX_ELEMENTS 40

typedef HRESULT (WINAPI *pfn_create_factory)(REFIID, void **);
typedef HRESULT (WINAPI *pfn_d3d12_create_device)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);
typedef HRESULT (WINAPI *pfn_d3d12_serialize_rs)(const D3D12_ROOT_SIGNATURE_DESC *,
      D3D_ROOT_SIGNATURE_VERSION, ID3DBlob **, ID3DBlob **);
typedef HRESULT (WINAPI *pfn_d3d12_get_debug)(REFIID, void **);

/* One element of a signature (ISGN / OSGN, ISG1 / OSG1) */
struct sig_element
{
   char name[32];
   unsigned index;
   unsigned system_value;
   unsigned component_type; /* 1 uint, 2 sint, 3 float */
   unsigned reg;
   unsigned mask;
};

struct signature
{
   struct sig_element e[MAX_ELEMENTS];
   unsigned count;
};

static int s_failures;

static unsigned rd32(const unsigned char *p)
{
   return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

/* The chunk @fourcc of a container, NULL without it */
static const unsigned char *find_chunk(const unsigned char *b, size_t len, const char *fourcc, unsigned *size)
{
   unsigned n, i;
   if (len < 32 || memcmp(b, "DXBC", 4))
      return NULL;
   n = rd32(b + 28);
   for (i = 0; i < n && 32 + 4 * i + 4 <= len; i++)
   {
      unsigned off = rd32(b + 32 + 4 * i);
      if (off + 8 > len)
         return NULL;
      if (!memcmp(b + off, fourcc, 4))
      {
         *size = rd32(b + off + 4);
         if (off + 8 + *size > len)
            return NULL;
         return b + off + 8;
      }
   }
   return NULL;
}

/* A signature chunk read: @wide for ISG1 / OSG1's elements */
static int read_signature(const unsigned char *c, unsigned size, int wide, struct signature *sig)
{
   unsigned n, i, stride = wide ? 32 : 24;
   sig->count = 0;
   if (!c || size < 8)
      return 0;
   n = rd32(c);
   if (n > MAX_ELEMENTS || 8 + n * stride > size)
      return 0;
   for (i = 0; i < n; i++)
   {
      const unsigned char *e = c + 8 + i * stride + (wide ? 4 : 0);
      unsigned name = rd32(e);
      struct sig_element *o = &sig->e[i];
      size_t k;
      for (k = 0; k + 1 < sizeof(o->name) && name + k < size && c[name + k]; k++)
         o->name[k] = (char)c[name + k];
      o->name[k] = '\0';
      o->index = rd32(e + 4);
      o->system_value = rd32(e + 8);
      o->component_type = rd32(e + 12);
      o->reg = rd32(e + 16);
      o->mask = e[20];
   }
   sig->count = n;
   return 1;
}

static int get_signature(const unsigned char *b, size_t len, int output, struct signature *sig)
{
   unsigned size = 0;
   const unsigned char *c = find_chunk(b, len, output ? "OSG1" : "ISG1", &size);
   if (c)
      return read_signature(c, size, 1, sig);
   c = find_chunk(b, len, output ? "OSGN" : "ISGN", &size);
   return read_signature(c, size, 0, sig);
}

static DXGI_FORMAT format_of(unsigned component_type)
{
   switch (component_type)
   {
      case 1:  return DXGI_FORMAT_R32G32B32A32_UINT;
      case 2:  return DXGI_FORMAT_R32G32B32A32_SINT;
      default: return DXGI_FORMAT_R32G32B32A32_FLOAT;
   }
}

/* A vertex stage's input layout: each attribute from a buffer of its own */
static UINT input_layout(const struct signature *in, D3D11_INPUT_ELEMENT_DESC *d11, D3D12_INPUT_ELEMENT_DESC *d12)
{
   UINT n = 0, i;
   for (i = 0; i < in->count; i++)
   {
      if (in->e[i].system_value)
         continue; /* SV_VertexID and SV_InstanceID come from the draw */
      if (d11)
      {
         d11[n].SemanticName = in->e[i].name;
         d11[n].SemanticIndex = in->e[i].index;
         d11[n].Format = format_of(in->e[i].component_type);
         d11[n].InputSlot = n;
         d11[n].AlignedByteOffset = 0;
         d11[n].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
         d11[n].InstanceDataStepRate = 0;
      }
      if (d12)
      {
         d12[n].SemanticName = in->e[i].name;
         d12[n].SemanticIndex = in->e[i].index;
         d12[n].Format = format_of(in->e[i].component_type);
         d12[n].InputSlot = n;
         d12[n].AlignedByteOffset = 0;
         d12[n].InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
         d12[n].InstanceDataStepRate = 0;
      }
      n++;
   }
   return n;
}

static unsigned char *read_file(const char *path, size_t *len)
{
   FILE *f = fopen(path, "rb");
   unsigned char *b = NULL;
   long l;
   if (!f)
      return NULL;
   if (fseek(f, 0, SEEK_END) == 0 && (l = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0)
   {
      b = (unsigned char *)malloc((size_t)l);
      if (b && fread(b, 1, (size_t)l, f) != (size_t)l)
      {
         free(b);
         b = NULL;
      }
      *len = (size_t)l;
   }
   fclose(f);
   return b;
}

/* ------------------------------------------------------------------ */
/* The vertex stage in front of every pixel stage                      */
/* ------------------------------------------------------------------ */

/* Every varying a pixel stage may read, by location as rslc links them
 * (to POINTS_GS_LOCATION, the point coordinate's): written into @src, its
 * length returned */
#define VS_ALL_VARYINGS (POINTS_GS_LOCATION + 1)
static size_t vs_all_source(char *src)
{
   size_t n = 0;
   unsigned i;
   n += sprintf(src + n, "#version 450\n");
   for (i = 0; i < VS_ALL_VARYINGS; i++)
      n += sprintf(src + n, "layout(location = %u) out vec4 o%u;\n", i, i);
   n += sprintf(src + n, "void main()\n{\n   vec4 z = vec4(float(gl_VertexIndex));\n   gl_Position = z;\n");
   for (i = 0; i < VS_ALL_VARYINGS; i++)
      n += sprintf(src + n, "   o%u = z;\n", i);
   n += sprintf(src + n, "}\n");
   return n;
}

/* A vertex stage writing what @in, a geometry stage's input signature,
 * reads: each varying at its location (its TEXCOORD index) as the type it
 * is read as, written into @src, its length returned */
static size_t vs_for_source(char *src, const struct signature *in)
{
   size_t n = 0;
   unsigned i;
   n += sprintf(src + n, "#version 450\n");
   for (i = 0; i < in->count; i++)
   {
      const struct sig_element *e = &in->e[i];
      if (e->system_value || strcmp(e->name, "TEXCOORD") || e->index >= 32)
         continue;
      n += sprintf(src + n, "layout(location = %u) %sout %s o%u;\n", e->index,
            e->component_type == 3 ? "" : "flat ",
            e->component_type == 1 ? "uvec4" : e->component_type == 2 ? "ivec4" : "vec4", e->index);
   }
   n += sprintf(src + n, "void main()\n{\n   vec4 z = vec4(float(gl_VertexIndex));\n   gl_Position = z;\n");
   for (i = 0; i < in->count; i++)
   {
      const struct sig_element *e = &in->e[i];
      if (e->system_value || strcmp(e->name, "TEXCOORD") || e->index >= 32)
         continue;
      n += sprintf(src + n, "   o%u = %s(z);\n", e->index,
            e->component_type == 1 ? "uvec4" : e->component_type == 2 ? "ivec4" : "vec4");
   }
   n += sprintf(src + n, "}\n");
   return n;
}

static int compile_vs(const char *src, size_t len, enum rslc_dst dst, struct rslc_result *out)
{
   char err[256];
   struct rslc_opts opts;
   memset(&opts, 0, sizeof(opts));
   memset(out, 0, sizeof(*out));
   err[0] = '\0';
   opts.dst = dst;
   opts.version = 50;
   opts.dx_link_by_location = true;
   opts.err = err;
   opts.err_cap = sizeof(err);
   if (!rslc_compile(src, len, RSLC_STAGE_VERTEX, &opts, out))
   {
      printf("FAIL: a vertex stage in front of another: %s\n", err);
      return 0;
   }
   return 1;
}

static int compile_vs_all(enum rslc_dst dst, struct rslc_result *out)
{
   char src[2048];
   size_t len = vs_all_source(src);
   return compile_vs(src, len, dst, out);
}

/* ------------------------------------------------------------------ */
/* Direct3D 11                                                         */
/* ------------------------------------------------------------------ */

static void probe_d3d11(ID3D11Device *dev, const char *name, const unsigned char *b, size_t len)
{
   HRESULT hr = E_FAIL;
   if (!strncmp(name, "vs", 2))
   {
      ID3D11VertexShader *s = NULL;
      hr = ID3D11Device_CreateVertexShader(dev, b, len, NULL, &s);
      if (s)
         ID3D11VertexShader_Release(s);
      if (SUCCEEDED(hr))
      {
         struct signature in;
         D3D11_INPUT_ELEMENT_DESC el[MAX_ELEMENTS];
         UINT n;
         get_signature(b, len, 0, &in);
         n = input_layout(&in, el, NULL);
         if (n)
         {
            ID3D11InputLayout *il = NULL;
            hr = ID3D11Device_CreateInputLayout(dev, el, n, b, len, &il);
            if (il)
               ID3D11InputLayout_Release(il);
         }
      }
   }
   else if (!strncmp(name, "ps", 2))
   {
      ID3D11PixelShader *s = NULL;
      hr = ID3D11Device_CreatePixelShader(dev, b, len, NULL, &s);
      if (s)
         ID3D11PixelShader_Release(s);
   }
   else if (!strncmp(name, "gs", 2))
   {
      ID3D11GeometryShader *s = NULL;
      hr = ID3D11Device_CreateGeometryShader(dev, b, len, NULL, &s);
      if (s)
         ID3D11GeometryShader_Release(s);
   }
   if (FAILED(hr))
   {
      printf("FAIL: Direct3D 11 refuses %s: 0x%08lx\n", name, (unsigned long)hr);
      s_failures++;
   }
}

/* ------------------------------------------------------------------ */
/* Direct3D 12                                                         */
/* ------------------------------------------------------------------ */

static ID3D12RootSignature *make_root_signature(ID3D12Device *dev, pfn_d3d12_serialize_rs serialize)
{
   D3D12_DESCRIPTOR_RANGE ranges[4];
   D3D12_ROOT_PARAMETER params[4];
   D3D12_ROOT_SIGNATURE_DESC desc;
   ID3DBlob *blob = NULL, *err = NULL;
   ID3D12RootSignature *rs = NULL;
   unsigned i;
   static const D3D12_DESCRIPTOR_RANGE_TYPE types[4] = {
      D3D12_DESCRIPTOR_RANGE_TYPE_CBV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
      D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER };
   static const UINT counts[4] = { 16, 32, 8, 16 };
   memset(ranges, 0, sizeof(ranges));
   memset(params, 0, sizeof(params));
   for (i = 0; i < 4; i++)
   {
      ranges[i].RangeType = types[i];
      ranges[i].NumDescriptors = counts[i];
      ranges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
      params[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
      params[i].DescriptorTable.NumDescriptorRanges = 1;
      params[i].DescriptorTable.pDescriptorRanges = &ranges[i];
      params[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
   }
   memset(&desc, 0, sizeof(desc));
   desc.NumParameters = 4;
   desc.pParameters = params;
   desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
   if (FAILED(serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)))
   {
      printf("FAIL: root signature: %s\n", err ? (const char *)ID3D10Blob_GetBufferPointer(err) : "?");
      if (err)
         ID3D10Blob_Release(err);
      return NULL;
   }
   if (FAILED(ID3D12Device_CreateRootSignature(dev, 0, ID3D10Blob_GetBufferPointer(blob),
         ID3D10Blob_GetBufferSize(blob), &IID_ID3D12RootSignature, (void **)&rs)))
      rs = NULL;
   ID3D10Blob_Release(blob);
   return rs;
}

static void probe_d3d12(ID3D12Device *dev, ID3D12RootSignature *rs, const struct rslc_result *vs_all,
      const char *name, const unsigned char *b, size_t len)
{
   D3D12_GRAPHICS_PIPELINE_STATE_DESC d;
   D3D12_INPUT_ELEMENT_DESC el[MAX_ELEMENTS];
   struct signature in, out;
   ID3D12PipelineState *pso = NULL;
   HRESULT hr;
   unsigned i;
   const int is_vs = !strncmp(name, "vs", 2);
   struct rslc_result vs_gs;
   char src_vs[4096];
   size_t len_vs;
   int made_vs = 0;
   memset(&d, 0, sizeof(d));
   d.pRootSignature = rs;
   d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
   d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
   d.RasterizerState.DepthClipEnable = TRUE;
   d.SampleMask = 0xFFFFFFFFu;
   d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
   d.SampleDesc.Count = 1;
   for (i = 0; i < 8; i++)
      d.BlendState.RenderTarget[i].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
   if (is_vs)
   {
      d.VS.pShaderBytecode = b;
      d.VS.BytecodeLength = len;
      get_signature(b, len, 0, &in);
      d.InputLayout.pInputElementDescs = el;
      d.InputLayout.NumElements = input_layout(&in, NULL, el);
   }
   else if (!strncmp(name, "ps", 2))
   {
      d.VS.pShaderBytecode = vs_all->spirv;
      d.VS.BytecodeLength = vs_all->spirv_len * 4;
      d.PS.pShaderBytecode = b;
      d.PS.BytecodeLength = len;
      get_signature(b, len, 1, &out);
      for (i = 0; i < out.count; i++)
      {
         if (out.e[i].system_value == 64 && out.e[i].reg < 8) /* SV_Target */
         {
            d.RTVFormats[out.e[i].reg] = format_of(out.e[i].component_type);
            if (d.NumRenderTargets < out.e[i].reg + 1)
               d.NumRenderTargets = out.e[i].reg + 1;
         }
         else if (!strcmp(out.e[i].name, "SV_Depth") || !strcmp(out.e[i].name, "SV_DEPTH"))
         {
            d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
            d.DepthStencilState.DepthEnable = TRUE;
            d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
            d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
         }
      }
      /* a target left unset reads as written to nothing */
      for (i = 0; i < d.NumRenderTargets; i++)
         if (d.RTVFormats[i] == DXGI_FORMAT_UNKNOWN)
            d.RTVFormats[i] = DXGI_FORMAT_R8G8B8A8_UNORM;
   }
   else
   {
      /* a geometry stage behind the vertex stage that writes every varying,
       * drawing nothing, of the primitive its PSV0 says it takes */
      unsigned psv_size, prim;
      const unsigned char *psv = find_chunk(b, len, "PSV0", &psv_size);
      if (!psv || psv_size < 8)
      {
         printf("FAIL: %s has no PSV0\n", name);
         s_failures++;
         return;
      }
      prim = rd32(psv + 4); /* GSInfo.InputPrimitive, a D3D_PRIMITIVE */
      switch (prim)
      {
         case 1: d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT; break;
         case 2: case 6: d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; break;
         case 3: case 7: break;
         default:
            printf("FAIL: %s takes primitive %u\n", name, prim);
            s_failures++;
            return;
      }
      /* its inputs as it reads them (a Latte geometry stage's are the
       * vertex stage's integers) */
      get_signature(b, len, 0, &in);
      len_vs = vs_for_source(src_vs, &in);
      if (!compile_vs(src_vs, len_vs, RSLC_DST_DXIL, &vs_gs))
      {
         s_failures++;
         return;
      }
      made_vs = 1;
      d.VS.pShaderBytecode = vs_gs.spirv;
      d.VS.BytecodeLength = vs_gs.spirv_len * 4;
      d.GS.pShaderBytecode = b;
      d.GS.BytecodeLength = len;
   }
   hr = ID3D12Device_CreateGraphicsPipelineState(dev, &d, &IID_ID3D12PipelineState, (void **)&pso);
   if (pso)
      ID3D12PipelineState_Release(pso);
   if (made_vs)
   {
      struct rslc_opts defaults;
      memset(&defaults, 0, sizeof(defaults));
      rslc_result_free(&vs_gs, &defaults);
   }
   if (FAILED(hr))
   {
      printf("FAIL: Direct3D 12 refuses %s: 0x%08lx\n", name, (unsigned long)hr);
      s_failures++;
   }
}

/* ------------------------------------------------------------------ */

static int ends_with(const char *s, const char *tail)
{
   size_t a = strlen(s), b = strlen(tail);
   return a >= b && !strcmp(s + a - b, tail);
}

int main(int argc, char **argv)
{
   const int hardware = getenv("D3D_PROBE_HARDWARE") != NULL;
   HMODULE d3d12 = NULL, dxgi = NULL;
   ID3D11Device *dev11 = NULL;
   ID3D11DeviceContext *ctx11 = NULL;
   ID3D12Device *dev12 = NULL;
   ID3D12RootSignature *rs = NULL;
   struct rslc_result vs_all;
   D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0, got;
   char pattern[MAX_PATH];
   WIN32_FIND_DATAA fd;
   HANDLE h;
   int n11 = 0, n12 = 0, n12_gs = 0;
   if (argc < 2)
   {
      printf("usage: d3d_probe <folder>\n");
      return 2;
   }

   if (FAILED(D3D11CreateDevice(NULL, hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP,
         NULL, 0, &fl, 1, D3D11_SDK_VERSION, &dev11, &got, &ctx11)))
   {
      printf("FAIL: no Direct3D 11 device\n");
      return 1;
   }

   d3d12 = LoadLibraryA("d3d12.dll");
   dxgi = LoadLibraryA("dxgi.dll");
   if (d3d12 && dxgi)
   {
      pfn_create_factory create_factory = (pfn_create_factory)(void (*)(void))GetProcAddress(dxgi, "CreateDXGIFactory1");
      pfn_d3d12_create_device create_device = (pfn_d3d12_create_device)(void (*)(void))GetProcAddress(d3d12, "D3D12CreateDevice");
      pfn_d3d12_serialize_rs serialize = (pfn_d3d12_serialize_rs)(void (*)(void))GetProcAddress(d3d12, "D3D12SerializeRootSignature");
      IDXGIFactory4 *factory = NULL;
      IUnknown *adapter = NULL;
      if (create_factory && create_device && serialize
            && SUCCEEDED(create_factory(&IID_IDXGIFactory4, (void **)&factory)))
      {
         if (!hardware)
            IDXGIFactory4_EnumWarpAdapter(factory, &IID_IUnknown, (void **)&adapter);
         if (SUCCEEDED(create_device(adapter, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&dev12)))
            rs = make_root_signature(dev12, serialize);
         if (adapter)
            IUnknown_Release(adapter);
         IDXGIFactory4_Release(factory);
      }
   }
   if (!dev12 || !rs)
   {
      printf("FAIL: no Direct3D 12 device\n");
      return 1;
   }
   if (!compile_vs_all(RSLC_DST_DXIL, &vs_all))
      return 1;

   sprintf(pattern, "%.*s\\*", (int)(sizeof(pattern) - 3), argv[1]);
   h = FindFirstFileA(pattern, &fd);
   if (h == INVALID_HANDLE_VALUE)
   {
      printf("FAIL: nothing in %s\n", argv[1]);
      return 1;
   }
   do
   {
      char path[MAX_PATH * 2];
      unsigned char *b;
      size_t len = 0;
      const int is_dxbc = ends_with(fd.cFileName, ".dxbc");
      if (!is_dxbc && !ends_with(fd.cFileName, ".dxil"))
         continue;
      sprintf(path, "%s\\%s", argv[1], fd.cFileName);
      b = read_file(path, &len);
      if (!b)
      {
         printf("FAIL: cannot read %s\n", path);
         s_failures++;
         continue;
      }
      if (is_dxbc)
      {
         probe_d3d11(dev11, fd.cFileName, b, len);
         n11++;
      }
      else
      {
         probe_d3d12(dev12, rs, &vs_all, fd.cFileName, b, len);
         n12++;
         n12_gs += !strncmp(fd.cFileName, "gs", 2);
      }
      free(b);
   } while (FindNextFileA(h, &fd));
   FindClose(h);

   printf("d3d_probe: %d stages made by Direct3D 11, %d by Direct3D 12, %d of them geometry (%s)\n",
         n11, n12, n12_gs, hardware ? "the device's" : "WARP");
   if (!n11 || !n12 || !n12_gs)
   {
      printf("FAIL: a runtime was given nothing, or Direct3D 12 no geometry stage\n");
      s_failures++;
   }
   {
      struct rslc_opts defaults;
      memset(&defaults, 0, sizeof(defaults));
      rslc_result_free(&vs_all, &defaults);
   }
   ID3D12RootSignature_Release(rs);
   ID3D12Device_Release(dev12);
   ID3D11DeviceContext_Release(ctx11);
   ID3D11Device_Release(dev11);
   printf(s_failures ? "d3d_probe: %d failure(s)\n" : "d3d_probe: all passed\n", s_failures);
   return s_failures ? 1 : 0;
}
