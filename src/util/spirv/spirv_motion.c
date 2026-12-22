/* A vertex shader's motion variant (spirv_motion.h). C89.
 *
 * The module is copied an instruction at a time; added on the way are the
 * interface ids on the entry point, the decorations before the first
 * global, the types, constants and variables before the first function,
 * and before each return of main the code that keeps and passes on the
 * position. A type the module has already (a scalar or vector, which may be
 * declared only once) is used as it is. */

#include <string.h>

#include "spirv_motion.h"
#include "spirv_ops.h"

enum
{
   SM_STORAGE_INPUT = 1,
   SM_STORAGE_UNIFORM = 2,
   SM_STORAGE_OUTPUT = 3,
   SM_STORAGE_PUSH_CONSTANT = 9,
   SM_STORAGE_STORAGE_BUFFER = 12
};

#define SM_MAX_VARS 64

/* What the first pass finds */
struct sm_scan
{
   uint32_t version;
   size_t entry;            /* the vertex entry point's word, 0 for none */
   uint32_t main_id;
   size_t first_global;     /* the first type, constant or global variable */
   size_t first_function;
   uint32_t t_int, t_uint, t_float, t_vec4, t_bool;
   uint32_t position_var;   /* a variable decorated Position */
   uint32_t position_struct, position_member; /* or a block's member */
   uint32_t position_block_var;
   uint32_t vertex_index_var, instance_index_var;
   uint32_t output_vars[SM_MAX_VARS];
   unsigned output_count;
   uint32_t located[SM_MAX_VARS], location[SM_MAX_VARS];
   unsigned located_count;
   /* each variable's pointer type, and each pointer type's pointee */
   uint32_t var_ids[SM_MAX_VARS * 4], var_types[SM_MAX_VARS * 4];
   unsigned var_count;
   uint32_t ptr_ids[SM_MAX_VARS * 8], ptr_pointee[SM_MAX_VARS * 8];
   unsigned ptr_count;
};

static uint32_t sm_pointee_of_var(const struct sm_scan *s, uint32_t var)
{
   unsigned i, j;
   for (i = 0; i < s->var_count; i++)
      if (s->var_ids[i] == var)
         for (j = 0; j < s->ptr_count; j++)
            if (s->ptr_ids[j] == s->var_types[i])
               return s->ptr_pointee[j];
   return 0;
}

static int sm_scan_module(const uint32_t *w, size_t n, struct sm_scan *s)
{
   size_t i = 5;
   uint32_t current_function = 0;
   unsigned k;
   memset(s, 0, sizeof(*s));
   s->version = w[1];
   while (i < n)
   {
      const uint32_t op = w[i] & 0xFFFFu, len = w[i] >> 16;
      if (len == 0 || i + len > n)
         return 0;
      switch (op)
      {
         case SpvOpEntryPoint:
            if (w[i + 1] == SpvExecutionModelVertex && !s->entry)
            {
               s->entry = i;
               s->main_id = w[i + 2];
            }
            break;
         case SpvOpDecorate:
            if (len >= 4 && w[i + 2] == SpvDecorationBuiltIn)
            {
               if (w[i + 3] == SpvBuiltInPosition)
                  s->position_var = w[i + 1];
               else if (w[i + 3] == SpvBuiltInVertexIndex)
                  s->vertex_index_var = w[i + 1];
               else if (w[i + 3] == SpvBuiltInInstanceIndex)
                  s->instance_index_var = w[i + 1];
            }
            else if (len >= 4 && w[i + 2] == SpvDecorationLocation && s->located_count < SM_MAX_VARS)
            {
               s->located[s->located_count] = w[i + 1];
               s->location[s->located_count++] = w[i + 3];
            }
            break;
         case SpvOpMemberDecorate:
            if (len >= 5 && w[i + 3] == SpvDecorationBuiltIn && w[i + 4] == SpvBuiltInPosition)
            {
               s->position_struct = w[i + 1];
               s->position_member = w[i + 2];
            }
            break;
         case SpvOpTypeInt:
            if (!s->first_global)
               s->first_global = i;
            if (w[i + 2] == 32)
            {
               if (w[i + 3])
                  s->t_int = w[i + 1];
               else
                  s->t_uint = w[i + 1];
            }
            break;
         case SpvOpTypeFloat:
            if (!s->first_global)
               s->first_global = i;
            if (w[i + 2] == 32)
               s->t_float = w[i + 1];
            break;
         case SpvOpTypeBool:
            if (!s->first_global)
               s->first_global = i;
            s->t_bool = w[i + 1];
            break;
         case SpvOpTypeVector:
            if (!s->first_global)
               s->first_global = i;
            if (w[i + 2] == s->t_float && s->t_float && w[i + 3] == 4)
               s->t_vec4 = w[i + 1];
            break;
         case SpvOpTypePointer:
            if (!s->first_global)
               s->first_global = i;
            if (s->ptr_count < SM_MAX_VARS * 8)
            {
               s->ptr_ids[s->ptr_count] = w[i + 1];
               s->ptr_pointee[s->ptr_count++] = w[i + 3];
            }
            break;
         case SpvOpVariable:
            if (!s->first_global)
               s->first_global = i;
            if (current_function)
               break;
            if (s->var_count < SM_MAX_VARS * 4)
            {
               s->var_ids[s->var_count] = w[i + 2];
               s->var_types[s->var_count++] = w[i + 1];
            }
            if (w[i + 3] == SM_STORAGE_OUTPUT && s->output_count < SM_MAX_VARS)
               s->output_vars[s->output_count++] = w[i + 2];
            break;
         case SpvOpFunction:
            if (!s->first_function)
               s->first_function = i;
            current_function = w[i + 2];
            break;
         case SpvOpFunctionEnd:
            current_function = 0;
            break;
         default:
            if (!s->first_global && ((op >= SpvOpTypeVoid && op <= 39) || (op >= SpvOpConstantTrue && op <= 52)))
               s->first_global = i;
            break;
      }
      i += len;
   }
   if (!s->entry || !s->first_global || !s->first_function || !s->t_float || !s->t_vec4)
      return 0;
   /* the block holding the position: the output variable of its type */
   if (!s->position_var && s->position_struct)
      for (k = 0; k < s->output_count; k++)
         if (sm_pointee_of_var(s, s->output_vars[k]) == s->position_struct)
            s->position_block_var = s->output_vars[k];
   return s->position_var || s->position_block_var;
}

/* ------------------------------------------------------------------ */
/* Writing                                                             */
/* ------------------------------------------------------------------ */

struct sm_out
{
   uint32_t *w;
   size_t n, cap;
   int overflow;
   uint32_t bound;
};

static void sm_word(struct sm_out *o, uint32_t v)
{
   if (o->n >= o->cap)
   {
      o->overflow = 1;
      return;
   }
   o->w[o->n++] = v;
}

static void sm_op(struct sm_out *o, uint32_t op, unsigned count, const uint32_t *operands)
{
   unsigned i;
   sm_word(o, op | ((uint32_t)(count + 1) << 16));
   for (i = 0; i < count; i++)
      sm_word(o, operands[i]);
}

static void sm_op2(struct sm_out *o, uint32_t op, uint32_t a, uint32_t b)
{
   uint32_t v[2];
   v[0] = a;
   v[1] = b;
   sm_op(o, op, 2, v);
}

static void sm_op3(struct sm_out *o, uint32_t op, uint32_t a, uint32_t b, uint32_t c)
{
   uint32_t v[3];
   v[0] = a;
   v[1] = b;
   v[2] = c;
   sm_op(o, op, 3, v);
}

static void sm_op4(struct sm_out *o, uint32_t op, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
   uint32_t v[4];
   v[0] = a;
   v[1] = b;
   v[2] = c;
   v[3] = d;
   sm_op(o, op, 4, v);
}

static void sm_op5(struct sm_out *o, uint32_t op, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e)
{
   uint32_t v[5];
   v[0] = a;
   v[1] = b;
   v[2] = c;
   v[3] = d;
   v[4] = e;
   sm_op(o, op, 5, v);
}

static uint32_t sm_id(struct sm_out *o)
{
   return o->bound++;
}

/* The ids the added code names */
struct sm_ids
{
   uint32_t t_int, t_uint, t_float, t_vec4, t_bool;
   uint32_t new_int, new_uint, new_float, new_vec4, new_bool; /* those added */
   uint32_t t_rtarr, t_hist, t_ptr_hist, t_ptr_hist_vec4;
   uint32_t t_push, t_ptr_push, t_ptr_push_uint, t_ptr_push_int;
   uint32_t t_ptr_out_vec4, t_ptr_in_int;
   uint32_t c_int[5], c_member;
   uint32_t var_hist, var_push, var_cur, var_prev;
   uint32_t var_vi, var_ii;       /* the module's or added */
   uint32_t vi_type, ii_type;     /* what they load as */
   int add_vi, add_ii;
   uint32_t location;
   uint32_t storage;              /* the history's storage class */
};

static void sm_decorations(struct sm_out *o, const struct sm_ids *d)
{
   sm_op3(o, SpvOpDecorate, d->t_rtarr, SpvDecorationArrayStride, 16);
   sm_op2(o, SpvOpDecorate, d->t_hist,
         d->storage == SM_STORAGE_UNIFORM ? SpvDecorationBufferBlock : SpvDecorationBlock);
   sm_op4(o, SpvOpMemberDecorate, d->t_hist, 0, SpvDecorationOffset, 0);
   sm_op3(o, SpvOpDecorate, d->var_hist, SpvDecorationDescriptorSet, SPIRV_MOTION_SET);
   sm_op3(o, SpvOpDecorate, d->var_hist, SpvDecorationBinding, 0);
   sm_op2(o, SpvOpDecorate, d->t_push, SpvDecorationBlock);
   sm_op4(o, SpvOpMemberDecorate, d->t_push, 0, SpvDecorationOffset, 0);
   sm_op4(o, SpvOpMemberDecorate, d->t_push, 1, SpvDecorationOffset, 4);
   sm_op4(o, SpvOpMemberDecorate, d->t_push, 2, SpvDecorationOffset, 8);
   sm_op4(o, SpvOpMemberDecorate, d->t_push, 3, SpvDecorationOffset, 12);
   sm_op4(o, SpvOpMemberDecorate, d->t_push, 4, SpvDecorationOffset, 16);
   sm_op3(o, SpvOpDecorate, d->var_cur, SpvDecorationLocation, d->location);
   sm_op3(o, SpvOpDecorate, d->var_prev, SpvDecorationLocation, d->location + 1);
   if (d->add_vi)
      sm_op3(o, SpvOpDecorate, d->var_vi, SpvDecorationBuiltIn, SpvBuiltInVertexIndex);
   if (d->add_ii)
      sm_op3(o, SpvOpDecorate, d->var_ii, SpvDecorationBuiltIn, SpvBuiltInInstanceIndex);
}

static void sm_globals(struct sm_out *o, const struct sm_ids *d)
{
   unsigned i;
   uint32_t s[6];
   if (d->new_int)
      sm_op3(o, SpvOpTypeInt, d->t_int, 32, 1);
   if (d->new_uint)
      sm_op3(o, SpvOpTypeInt, d->t_uint, 32, 0);
   if (d->new_bool)
   {
      uint32_t id = d->t_bool;
      sm_op(o, SpvOpTypeBool, 1, &id);
   }
   sm_op2(o, SpvOpTypeRuntimeArray, d->t_rtarr, d->t_vec4);
   sm_op2(o, SpvOpTypeStruct, d->t_hist, d->t_rtarr);
   sm_op3(o, SpvOpTypePointer, d->t_ptr_hist, d->storage, d->t_hist);
   sm_op3(o, SpvOpTypePointer, d->t_ptr_hist_vec4, d->storage, d->t_vec4);
   /* the push block: first, prev, base_vertex, base_instance, per_instance */
   s[0] = d->t_push;
   s[1] = d->t_uint;
   s[2] = d->t_int;
   s[3] = d->t_int;
   s[4] = d->t_int;
   s[5] = d->t_uint;
   sm_op(o, SpvOpTypeStruct, 6, s);
   sm_op3(o, SpvOpTypePointer, d->t_ptr_push, SM_STORAGE_PUSH_CONSTANT, d->t_push);
   sm_op3(o, SpvOpTypePointer, d->t_ptr_push_uint, SM_STORAGE_PUSH_CONSTANT, d->t_uint);
   sm_op3(o, SpvOpTypePointer, d->t_ptr_push_int, SM_STORAGE_PUSH_CONSTANT, d->t_int);
   sm_op3(o, SpvOpTypePointer, d->t_ptr_out_vec4, SM_STORAGE_OUTPUT, d->t_vec4);
   if (d->add_vi || d->add_ii)
      sm_op3(o, SpvOpTypePointer, d->t_ptr_in_int, SM_STORAGE_INPUT, d->t_int);
   for (i = 0; i < 5; i++)
      sm_op3(o, SpvOpConstant, d->t_int, d->c_int[i], i);
   if (d->c_member)
      sm_op3(o, SpvOpConstant, d->t_int, d->c_member, 0); /* (its value is set below) */
   sm_op3(o, SpvOpVariable, d->t_ptr_hist, d->var_hist, d->storage);
   sm_op3(o, SpvOpVariable, d->t_ptr_push, d->var_push, SM_STORAGE_PUSH_CONSTANT);
   sm_op3(o, SpvOpVariable, d->t_ptr_out_vec4, d->var_cur, SM_STORAGE_OUTPUT);
   sm_op3(o, SpvOpVariable, d->t_ptr_out_vec4, d->var_prev, SM_STORAGE_OUTPUT);
   if (d->add_vi)
      sm_op3(o, SpvOpVariable, d->t_ptr_in_int, d->var_vi, SM_STORAGE_INPUT);
   if (d->add_ii)
      sm_op3(o, SpvOpVariable, d->t_ptr_in_int, d->var_ii, SM_STORAGE_INPUT);
}

/* An index builtin's value as an int */
static uint32_t sm_load_index(struct sm_out *o, const struct sm_ids *d, uint32_t var, uint32_t type)
{
   uint32_t v = sm_id(o);
   sm_op3(o, SpvOpLoad, type, v, var);
   if (type != d->t_int)
   {
      uint32_t c = sm_id(o);
      sm_op3(o, SpvOpBitcast, d->t_int, c, v);
      v = c;
   }
   return v;
}

static uint32_t sm_push_field(struct sm_out *o, const struct sm_ids *d, unsigned member, int is_uint)
{
   uint32_t p = sm_id(o), v = sm_id(o);
   sm_op4(o, SpvOpAccessChain, is_uint ? d->t_ptr_push_uint : d->t_ptr_push_int, p, d->var_push, d->c_int[member]);
   sm_op3(o, SpvOpLoad, is_uint ? d->t_uint : d->t_int, v, p);
   return v;
}

/* Before a return of main: keep the position, pass on both */
static void sm_epilogue(struct sm_out *o, const struct sm_ids *d, const struct sm_scan *s)
{
   uint32_t pos = sm_id(o), vi, ii, first, prev, bv, bi, per;
   uint32_t rel, irel, relu, irelu, scaled, off, idx, hp, has, prevu, pidx, sidx, qp, q;
   if (s->position_var)
      sm_op3(o, SpvOpLoad, d->t_vec4, pos, s->position_var);
   else
   {
      uint32_t pc = sm_id(o);
      sm_op4(o, SpvOpAccessChain, d->t_ptr_out_vec4, pc, s->position_block_var, d->c_member);
      sm_op3(o, SpvOpLoad, d->t_vec4, pos, pc);
   }
   vi = sm_load_index(o, d, d->var_vi, d->vi_type);
   ii = sm_load_index(o, d, d->var_ii, d->ii_type);
   first = sm_push_field(o, d, 0, 1);
   prev = sm_push_field(o, d, 1, 0);
   bv = sm_push_field(o, d, 2, 0);
   bi = sm_push_field(o, d, 3, 0);
   per = sm_push_field(o, d, 4, 1);
   rel = sm_id(o);
   sm_op4(o, SpvOpISub, d->t_int, rel, vi, bv);
   irel = sm_id(o);
   sm_op4(o, SpvOpISub, d->t_int, irel, ii, bi);
   relu = sm_id(o);
   sm_op3(o, SpvOpBitcast, d->t_uint, relu, rel);
   irelu = sm_id(o);
   sm_op3(o, SpvOpBitcast, d->t_uint, irelu, irel);
   scaled = sm_id(o);
   sm_op4(o, SpvOpIMul, d->t_uint, scaled, irelu, per);
   off = sm_id(o);
   sm_op4(o, SpvOpIAdd, d->t_uint, off, relu, scaled);
   idx = sm_id(o);
   sm_op4(o, SpvOpIAdd, d->t_uint, idx, first, off);
   hp = sm_id(o);
   sm_op5(o, SpvOpAccessChain, d->t_ptr_hist_vec4, hp, d->var_hist, d->c_int[0], idx);
   sm_op2(o, SpvOpStore, hp, pos);
   has = sm_id(o);
   sm_op4(o, SpvOpSGreaterThanEqual, d->t_bool, has, prev, d->c_int[0]);
   prevu = sm_id(o);
   sm_op3(o, SpvOpBitcast, d->t_uint, prevu, prev);
   pidx = sm_id(o);
   sm_op4(o, SpvOpIAdd, d->t_uint, pidx, prevu, off);
   sidx = sm_id(o);
   sm_op5(o, SpvOpSelect, d->t_uint, sidx, has, pidx, idx);
   qp = sm_id(o);
   sm_op5(o, SpvOpAccessChain, d->t_ptr_hist_vec4, qp, d->var_hist, d->c_int[0], sidx);
   q = sm_id(o);
   sm_op3(o, SpvOpLoad, d->t_vec4, q, qp);
   sm_op2(o, SpvOpStore, d->var_cur, pos);
   sm_op2(o, SpvOpStore, d->var_prev, q);
}

size_t spirv_motion_variant(const uint32_t *in, size_t in_words,
      uint32_t *out, size_t out_cap, unsigned *location_out)
{
   struct sm_scan *s;
   struct sm_scan scan;
   struct sm_ids d;
   struct sm_out o;
   size_t i;
   unsigned k, j;
   uint32_t location = 0, current_function = 0;
   s = &scan;
   if (in_words < 5 || in[0] != 0x07230203u || !sm_scan_module(in, in_words, s))
      return 0;
   /* the locations after the shader's own outputs' */
   for (k = 0; k < s->located_count; k++)
      for (j = 0; j < s->output_count; j++)
         if (s->located[k] == s->output_vars[j] && s->location[k] + 1 > location)
            location = s->location[k] + 1;
   if (location + 2 > 32)
      return 0;

   memset(&o, 0, sizeof(o));
   o.w = out;
   o.cap = out_cap;
   o.bound = in[3];
   memset(&d, 0, sizeof(d));
   d.location = location;
   d.storage = s->version >= 0x00010300u ? SM_STORAGE_STORAGE_BUFFER : SM_STORAGE_UNIFORM;
   d.t_float = s->t_float;
   d.t_vec4 = s->t_vec4;
   d.t_int = s->t_int ? s->t_int : (d.new_int = sm_id(&o));
   d.t_uint = s->t_uint ? s->t_uint : (d.new_uint = sm_id(&o));
   d.t_bool = s->t_bool ? s->t_bool : (d.new_bool = sm_id(&o));
   d.t_rtarr = sm_id(&o);
   d.t_hist = sm_id(&o);
   d.t_ptr_hist = sm_id(&o);
   d.t_ptr_hist_vec4 = sm_id(&o);
   d.t_push = sm_id(&o);
   d.t_ptr_push = sm_id(&o);
   d.t_ptr_push_uint = sm_id(&o);
   d.t_ptr_push_int = sm_id(&o);
   d.t_ptr_out_vec4 = sm_id(&o);
   for (k = 0; k < 5; k++)
      d.c_int[k] = sm_id(&o);
   if (!s->position_var)
      d.c_member = sm_id(&o);
   d.var_hist = sm_id(&o);
   d.var_push = sm_id(&o);
   d.var_cur = sm_id(&o);
   d.var_prev = sm_id(&o);
   d.add_vi = !s->vertex_index_var;
   d.add_ii = !s->instance_index_var;
   if (d.add_vi || d.add_ii)
      d.t_ptr_in_int = sm_id(&o);
   d.var_vi = d.add_vi ? sm_id(&o) : s->vertex_index_var;
   d.var_ii = d.add_ii ? sm_id(&o) : s->instance_index_var;
   d.vi_type = d.add_vi ? d.t_int : sm_pointee_of_var(s, d.var_vi);
   d.ii_type = d.add_ii ? d.t_int : sm_pointee_of_var(s, d.var_ii);
   if (!d.vi_type || !d.ii_type)
      return 0;

   /* the header, its bound set once the ids are all handed out */
   for (i = 0; i < 5; i++)
      sm_word(&o, in[i]);
   i = 5;
   while (i < in_words)
   {
      const uint32_t op = in[i] & 0xFFFFu, len = in[i] >> 16;
      if (i == s->first_global)
         sm_decorations(&o, &d);
      if (i == s->first_function)
         sm_globals(&o, &d);
      if (op == SpvOpFunction)
         current_function = in[i + 2];
      if (op == SpvOpReturn && current_function == s->main_id)
         sm_epilogue(&o, &d, s);
      if (i == s->entry)
      {
         /* the entry point with the added interface */
         uint32_t extra = 2 + (uint32_t)d.add_vi + (uint32_t)d.add_ii
               + (s->version >= 0x00010400u ? 2u : 0u);
         size_t w;
         sm_word(&o, op | ((len + extra) << 16));
         for (w = 1; w < len; w++)
            sm_word(&o, in[i + w]);
         sm_word(&o, d.var_cur);
         sm_word(&o, d.var_prev);
         if (d.add_vi)
            sm_word(&o, d.var_vi);
         if (d.add_ii)
            sm_word(&o, d.var_ii);
         if (s->version >= 0x00010400u)
         {
            sm_word(&o, d.var_hist);
            sm_word(&o, d.var_push);
         }
      }
      else
      {
         size_t w;
         for (w = 0; w < len; w++)
            sm_word(&o, in[i + w]);
      }
      if (op == SpvOpFunctionEnd)
         current_function = 0;
      i += len;
   }
   if (o.overflow)
      return 0;
   out[3] = o.bound;
   /* the position's member index (a constant written before it was known) */
   if (d.c_member)
   {
      for (i = 5; i < o.n; i += out[i] >> 16)
         if ((out[i] & 0xFFFFu) == SpvOpConstant && out[i + 2] == d.c_member)
         {
            out[i + 3] = s->position_member;
            break;
         }
   }
   if (location_out)
      *location_out = location;
   return o.n;
}
