/* The guest's expanded, frame, unit and block heaps (guest_heap.h). Address sums
 * are taken in 64 bits, so a size or alignment near 4 GiB fails instead of
 * wrapping into the heap. */

#include <string.h>
#include <retro_endianness.h>

#include "guest_heap.h"

#define HB_START 0x18
#define HB_END   0x1C
#define HB_FLAGS 0x33

#define G32 0x100000000ULL

static uint32_t rd32(uint8_t *b, uint32_t a)
{
   return retro_get_unaligned_32be(b + a);
}

static void wr32(uint8_t *b, uint32_t a, uint32_t v)
{
   retro_set_unaligned_32be(b + a, v);
}

static unsigned flags_of(uint8_t *b, uint32_t heap)
{
   return b[heap + HB_FLAGS];
}

/* the low bits an alignment keeps clear, as the console's sums do */
static uint64_t align_mask(uint32_t a)
{
   return ~(uint64_t)(uint32_t)(a - 1);
}

/* a guest alignment, its sign dropped */
static uint32_t align_abs(int32_t alignment)
{
   return alignment < 0 ? 0u - (uint32_t)alignment : (uint32_t)alignment;
}

/* -------- expanded heap -------- */

#define EX_FREE  0x40
#define EX_USED  0x48
/* in the host's order, as Cemu kept them */
#define EX_GROUP 0x50
#define EX_MODE  0x52

#define MB_FIELDS 0x00
#define MB_SIZE   0x04
#define MB_PREV   0x08
#define MB_NEXT   0x0C
#define MB_TYPE   0x10
#define MB        0x14

#define MB_FREE 0x4652 /* 'FR' */
#define MB_USED 0x5544 /* 'UD' */

#define DIR_HEAD 0
#define DIR_TAIL 1

static uint16_t rd16n(uint8_t *b, uint32_t a)
{
   uint16_t v;
   memcpy(&v, b + a, 2);
   return v;
}

static void wr16n(uint8_t *b, uint32_t a, uint16_t v)
{
   memcpy(b + a, &v, 2);
}

static uint64_t mb_end(uint8_t *b, uint32_t blk)
{
   return (uint64_t)blk + MB + rd32(b, blk + MB_SIZE);
}

static uint32_t mb_init(uint8_t *b, uint64_t s, uint64_t e, uint16_t type)
{
   const uint32_t blk = (uint32_t)s;
   memset(b + blk, 0, MB);
   retro_set_unaligned_16be(b + blk + MB_TYPE, type);
   wr32(b, blk + MB_SIZE, (uint32_t)(e - (s + MB)));
   return blk;
}

static void mb_region(uint8_t *b, uint32_t blk, uint64_t *s, uint64_t *e)
{
   *s = (uint64_t)blk - ((rd32(b, blk + MB_FIELDS) >> 8) & 0x7FFFFF);
   *e = mb_end(b, blk);
}

/* the block before, 0 if none */
static uint32_t chain_remove(uint8_t *b, uint32_t chain, uint32_t blk)
{
   const uint32_t prev = rd32(b, blk + MB_PREV);
   const uint32_t next = rd32(b, blk + MB_NEXT);
   if (prev)
      wr32(b, prev + MB_NEXT, next);
   else
      wr32(b, chain, next);
   if (next)
      wr32(b, next + MB_PREV, prev);
   else
      wr32(b, chain + 4, prev);
   return prev;
}

static uint32_t chain_insert(uint8_t *b, uint32_t chain, uint32_t blk, uint32_t prev)
{
   uint32_t next;
   wr32(b, blk + MB_PREV, prev);
   if (prev)
   {
      next = rd32(b, prev + MB_NEXT);
      wr32(b, prev + MB_NEXT, blk);
   }
   else
   {
      next = rd32(b, chain);
      wr32(b, chain, blk);
   }
   wr32(b, blk + MB_NEXT, next);
   if (next)
      wr32(b, next + MB_PREV, blk);
   else
      wr32(b, chain + 4, blk);
   return blk;
}

/* [s, e) back to the free blocks, joined with free neighbours */
static bool recycle(uint8_t *b, uint32_t heap, uint64_t s, uint64_t e, uint32_t fill)
{
   const uint32_t chain = heap + EX_FREE;
   const bool do_fill = (flags_of(b, heap) & GUEST_HEAP_OPT_FILL) != 0;
   uint64_t ns = s;
   uint64_t ne = e;
   uint32_t prev = 0;
   uint32_t find = rd32(b, chain);
   while (find)
   {
      if (find >= s)
      {
         if (find == e)
         {
            ne = mb_end(b, find);
            chain_remove(b, chain, find);
            if (do_fill)
               memset(b + find, (int)(fill & 0xFF), MB);
         }
         break;
      }
      prev = find;
      find = rd32(b, find + MB_NEXT);
   }
   if (prev && mb_end(b, prev) == s)
   {
      ns = prev;
      prev = chain_remove(b, chain, prev);
   }
   if (ne - ns < MB)
      return false;
   if (do_fill)
      memset(b + (uint32_t)s, (int)(fill & 0xFF), (size_t)(e - s));
   chain_insert(b, chain, mb_init(b, ns, ne, MB_FREE), prev);
   return true;
}

static uint32_t take_from_free(uint8_t *b, uint32_t heap, uint32_t free_blk, uint64_t mem,
      uint32_t size, int dir, uint32_t fill)
{
   const uint32_t chain = heap + EX_FREE;
   const unsigned flags = flags_of(b, heap);
   const bool margin = (rd16n(b, heap + EX_MODE) & EXPH_ALIGN_MARGIN) != 0;
   uint64_t fs, fe, ns, ne;
   uint32_t prev, blk, fields;
   mb_region(b, free_blk, &fs, &fe);
   ns = mem + size;
   ne = fe;
   fe = mem - MB;
   prev = chain_remove(b, chain, free_blk);
   if (fe - fs >= 0x18 && (dir != DIR_HEAD || margin))
      prev = chain_insert(b, chain, mb_init(b, fs, fe, MB_FREE), prev);
   else
      fe = fs;
   if (ne - ns >= 0x18 && (dir != DIR_TAIL || margin))
      chain_insert(b, chain, mb_init(b, ns, ne, MB_FREE), prev);
   else
      ns = ne;
   if (flags & GUEST_HEAP_OPT_CLEAR)
      memset(b + (uint32_t)fe, 0, (size_t)(ns - fe));
   else if (flags & GUEST_HEAP_OPT_FILL)
      memset(b + (uint32_t)fe, (int)(fill & 0xFF), (size_t)(ns - fe));
   blk = mb_init(b, mem - MB, ns, MB_USED);
   fields = 0;
   if (dir == DIR_TAIL)
      fields |= 0x80000000u;
   fields |= ((uint32_t)(blk - fe) & 0x7FFFFF) << 8;
   fields |= rd16n(b, heap + EX_GROUP) & 0xFF;
   wr32(b, blk + MB_FIELDS, fields);
   chain_insert(b, heap + EX_USED, blk, rd32(b, heap + EX_USED + 4));
   return (uint32_t)mem;
}

uint32_t exph_create(uint8_t *base, uint32_t start, uint32_t size, uint32_t *end)
{
   uint64_t s, e;
   uint32_t first;
   if (!start)
      return 0;
   s = ((uint64_t)start + 3) & ~(uint64_t)3;
   e = ((uint64_t)start + size) & ~(uint64_t)3;
   if (s > e || e - s < 0x6C || e >= G32)
      return 0;
   first = mb_init(base, s + EXPH_HEADER_SIZE, e, MB_FREE);
   wr32(base, (uint32_t)s + EX_FREE, first);
   wr32(base, (uint32_t)s + EX_FREE + 4, first);
   wr32(base, (uint32_t)s + EX_USED, 0);
   wr32(base, (uint32_t)s + EX_USED + 4, 0);
   wr16n(base, (uint32_t)s + EX_GROUP, 0);
   wr16n(base, (uint32_t)s + EX_MODE, 0);
   *end = (uint32_t)e;
   return (uint32_t)s;
}

uint32_t exph_alloc(uint8_t *b, uint32_t heap, uint32_t size, int32_t alignment, uint32_t fill)
{
   const bool first_fit = (rd16n(b, heap + EX_MODE) & EXPH_MODE_NEAR) == 0;
   const uint32_t a = align_abs(alignment);
   const uint64_t mask = align_mask(a);
   uint32_t found = 0;
   uint32_t found_size = 0xFFFFFFFFu;
   uint64_t mem = 0;
   uint32_t blk;
   if (alignment == 0 || size > 0xFFFFFFFCu)
      return 0;
   if (size == 0)
      size = 1;
   size = (size + 3) & ~3u;
   if (alignment < 0)
   {
      for (blk = rd32(b, heap + EX_FREE + 4); blk; blk = rd32(b, blk + MB_PREV))
      {
         const uint64_t bm = (uint64_t)blk + MB;
         const uint32_t ds = rd32(b, blk + MB_SIZE);
         uint64_t at;
         if (size > ds)
            continue;
         at = (bm + ds - size) & mask;
         if (at < bm || found_size <= ds)
            continue;
         found = blk;
         mem = at;
         found_size = ds;
         if (first_fit || found_size == size)
            break;
      }
      return found ? take_from_free(b, heap, found, mem, size, DIR_TAIL, fill) : 0;
   }
   for (blk = rd32(b, heap + EX_FREE); blk; blk = rd32(b, blk + MB_NEXT))
   {
      const uint64_t bm = (uint64_t)blk + MB;
      const uint64_t at = (bm + (a - 1)) & mask;
      const uint32_t ds = rd32(b, blk + MB_SIZE);
      if (ds < at - bm + size || found_size <= ds)
         continue;
      found = blk;
      mem = at;
      found_size = ds;
      if (first_fit || found_size == size)
         break;
   }
   return found ? take_from_free(b, heap, found, mem, size, DIR_HEAD, fill) : 0;
}

void exph_free(uint8_t *b, uint32_t heap, uint32_t mem, uint32_t fill)
{
   const uint32_t blk = mem - MB;
   uint64_t s, e;
   mb_region(b, blk, &s, &e);
   chain_remove(b, heap + EX_USED, blk);
   recycle(b, heap, s, e, fill);
}

uint32_t exph_resize(uint8_t *b, uint32_t heap, uint32_t mem, uint32_t size,
      uint32_t fill_alloc, uint32_t fill_free)
{
   const uint32_t blk = mem - MB;
   const uint32_t ds = rd32(b, blk + MB_SIZE);
   const uint32_t chain = heap + EX_FREE;
   const uint64_t blk_end = mb_end(b, blk);
   const unsigned flags = flags_of(b, heap);
   uint32_t f;
   if (ds == size)
      return ds;
   if (size <= ds)
   {
      wr32(b, blk + MB_SIZE, size);
      if (!recycle(b, heap, (uint64_t)mem + size, blk_end, fill_free))
         wr32(b, blk + MB_SIZE, ds);
      return rd32(b, blk + MB_SIZE);
   }
   for (f = rd32(b, chain); f; f = rd32(b, f + MB_NEXT))
   {
      uint64_t s, e, old_start;
      uint32_t prev;
      if (f != blk_end)
         continue;
      if ((uint64_t)size > (uint64_t)ds + rd32(b, f + MB_SIZE) + MB)
         return 0;
      mb_region(b, f, &s, &e);
      prev = chain_remove(b, chain, f);
      old_start = s;
      s = (uint64_t)mem + size;
      if (e - s < MB)
         s = e;
      wr32(b, blk + MB_SIZE, (uint32_t)(s - mem));
      if (e - s >= MB)
         chain_insert(b, chain, mb_init(b, s, e, MB_FREE), prev);
      if (flags & GUEST_HEAP_OPT_CLEAR)
         memset(b + (uint32_t)old_start, 0, (size_t)(s - old_start));
      else if (flags & GUEST_HEAP_OPT_FILL)
         memset(b + (uint32_t)old_start, (int)(fill_alloc & 0xFF), (size_t)(s - old_start));
      return rd32(b, blk + MB_SIZE);
   }
   return 0;
}

uint32_t exph_adjust(uint8_t *b, uint32_t heap)
{
   const uint32_t tail = rd32(b, heap + EX_FREE + 4);
   const uint32_t heap_end = rd32(b, heap + HB_END);
   uint32_t new_end;
   if (!tail || mb_end(b, tail) != heap_end)
      return 0;
   chain_remove(b, heap + EX_FREE, tail);
   new_end = heap_end - (MB + rd32(b, tail + MB_SIZE));
   wr32(b, heap + HB_END, new_end);
   return new_end - heap;
}

uint32_t exph_total_free(uint8_t *b, uint32_t heap)
{
   uint32_t total = 0;
   uint32_t blk;
   for (blk = rd32(b, heap + EX_FREE); blk; blk = rd32(b, blk + MB_NEXT))
      total += rd32(b, blk + MB_SIZE);
   return total;
}

uint32_t exph_allocatable(uint8_t *b, uint32_t heap, int32_t alignment)
{
   const uint32_t a = align_abs(alignment);
   const uint64_t mask = align_mask(a);
   uint32_t result = 0;
   uint32_t least_space = 0xFFFFFFFFu;
   uint32_t blk;
   if (alignment == 0)
      return 0;
   for (blk = rd32(b, heap + EX_FREE); blk; blk = rd32(b, blk + MB_NEXT))
   {
      const uint64_t bm = (uint64_t)blk + MB;
      const uint64_t be = mb_end(b, blk);
      const uint64_t at = (bm + (a - 1)) & mask;
      uint32_t sz, space;
      if (at >= be)
         continue;
      sz = (uint32_t)(be - at);
      space = (uint32_t)(at - bm);
      if (sz < result || (sz == result && least_space <= space))
         continue;
      least_space = space;
      result = sz;
   }
   return result;
}

uint16_t exph_set_mode(uint8_t *b, uint32_t heap, uint16_t mode)
{
   const uint16_t fields = rd16n(b, heap + EX_MODE);
   wr16n(b, heap + EX_MODE, (uint16_t)((fields & ~1u) | (mode & 1u)));
   return (uint16_t)(fields & 1u);
}

uint16_t exph_get_mode(uint8_t *b, uint32_t heap)
{
   return (uint16_t)(rd16n(b, heap + EX_MODE) & 1u);
}

uint16_t exph_set_group(uint8_t *b, uint32_t heap, uint16_t group)
{
   const uint16_t old = rd16n(b, heap + EX_GROUP);
   wr16n(b, heap + EX_GROUP, group);
   return old;
}

uint16_t exph_get_group(uint8_t *b, uint32_t heap)
{
   return rd16n(b, heap + EX_GROUP);
}

uint32_t exph_first_used(uint8_t *b, uint32_t heap)
{
   const uint32_t blk = rd32(b, heap + EX_USED);
   return blk ? blk + MB : 0;
}

uint32_t exph_next_used(uint8_t *b, uint32_t mem)
{
   const uint32_t blk = rd32(b, mem - MB + MB_NEXT);
   return blk ? blk + MB : 0;
}

uint32_t exph_block_size(uint8_t *b, uint32_t mem)
{
   return rd32(b, mem - MB + MB_SIZE);
}

uint16_t exph_block_group(uint8_t *b, uint32_t mem)
{
   return (uint16_t)(rd32(b, mem - MB + MB_FIELDS) & 0xFF);
}

uint16_t exph_block_dir(uint8_t *b, uint32_t mem)
{
   return (uint16_t)(rd32(b, mem - MB + MB_FIELDS) >> 31);
}

/* -------- frame heap -------- */

#define FR_HEAD   0x40
#define FR_TAIL   0x44
#define FR_STATES 0x48

#define ST_ID    0x0
#define ST_HEAD  0x4
#define ST_TAIL  0x8
#define ST_PREV  0xC
#define ST_SIZE  0x10

uint32_t frmh_create(uint8_t *base, uint32_t start, uint32_t size, uint32_t *end)
{
   const uint64_t s = ((uint64_t)start + 3) & ~(uint64_t)3;
   const uint64_t e = ((uint64_t)start + size) & ~(uint64_t)3;
   if (s == 0 || s > e || e - s < FRMH_HEADER_SIZE || e >= G32)
      return 0;
   wr32(base, (uint32_t)s + FR_HEAD, (uint32_t)s + FRMH_HEADER_SIZE);
   wr32(base, (uint32_t)s + FR_TAIL, (uint32_t)e);
   wr32(base, (uint32_t)s + FR_STATES, 0);
   *end = (uint32_t)e;
   return (uint32_t)s;
}

uint32_t frmh_allocatable(uint8_t *b, uint32_t heap, int32_t alignment)
{
   uint32_t a;
   uint64_t at;
   uint32_t tail;
   if (alignment < 0)
      return 0;
   a = (uint32_t)alignment;
   if (a == 0 || (a & (a - 1)) != 0)
      return 0;
   at = ((uint64_t)rd32(b, heap + FR_HEAD) + (a - 1)) & align_mask(a);
   tail = rd32(b, heap + FR_TAIL);
   return at <= tail ? (uint32_t)(tail - at) : 0;
}

static uint32_t frm_from_head(uint8_t *b, uint32_t heap, uint32_t size, uint32_t a)
{
   const uint32_t head = rd32(b, heap + FR_HEAD);
   const uint64_t at = ((uint64_t)head + (a - 1)) & align_mask(a);
   if (at + size > rd32(b, heap + FR_TAIL))
      return 0;
   wr32(b, heap + FR_HEAD, (uint32_t)(at + size));
   if (flags_of(b, heap) & GUEST_HEAP_OPT_CLEAR)
      memset(b + head, 0, (size_t)(at + size - head));
   return (uint32_t)at;
}

static uint32_t frm_from_tail(uint8_t *b, uint32_t heap, uint32_t size, uint32_t a)
{
   const uint32_t tail = rd32(b, heap + FR_TAIL);
   uint64_t at;
   if (size > tail)
      return 0;
   at = ((uint64_t)(tail - size)) & align_mask(a);
   if (at < rd32(b, heap + FR_HEAD))
      return 0;
   wr32(b, heap + FR_TAIL, (uint32_t)at);
   if (flags_of(b, heap) & GUEST_HEAP_OPT_CLEAR)
      memset(b + (uint32_t)at, 0, (size_t)(tail - at));
   return (uint32_t)at;
}

uint32_t frmh_alloc(uint8_t *b, uint32_t heap, uint32_t size, int32_t alignment)
{
   if (alignment == 0 || size > 0xFFFFFFFCu)
      return 0;
   if (size == 0)
      size = 4;
   size = (size + 3) & ~3u;
   if (alignment > 0)
      return frm_from_head(b, heap, size, (uint32_t)alignment);
   return frm_from_tail(b, heap, size, align_abs(alignment));
}

void frmh_free(uint8_t *b, uint32_t heap, uint32_t mode)
{
   if (mode & FRMH_FREE_HEAD)
   {
      wr32(b, heap + FR_STATES, 0);
      wr32(b, heap + FR_HEAD, rd32(b, heap + HB_START));
   }
   if (mode & FRMH_FREE_TAIL)
   {
      wr32(b, heap + FR_STATES, 0);
      wr32(b, heap + FR_TAIL, rd32(b, heap + HB_END));
   }
}

bool frmh_record(uint8_t *b, uint32_t heap, uint32_t id)
{
   const uint32_t head = rd32(b, heap + FR_HEAD);
   const uint32_t tail = rd32(b, heap + FR_TAIL);
   const uint32_t st = frm_from_head(b, heap, ST_SIZE, 4);
   if (!st)
      return false;
   wr32(b, st + ST_ID, id);
   wr32(b, st + ST_HEAD, head);
   wr32(b, st + ST_TAIL, tail);
   wr32(b, st + ST_PREV, rd32(b, heap + FR_STATES));
   wr32(b, heap + FR_STATES, st);
   return true;
}

bool frmh_free_by_state(uint8_t *b, uint32_t heap, uint32_t id)
{
   uint32_t st = rd32(b, heap + FR_STATES);
   while (st && id != 0 && rd32(b, st + ST_ID) != id)
      st = rd32(b, st + ST_PREV);
   if (!st)
      return false;
   wr32(b, heap + FR_HEAD, rd32(b, st + ST_HEAD));
   wr32(b, heap + FR_TAIL, rd32(b, st + ST_TAIL));
   wr32(b, heap + FR_STATES, rd32(b, st + ST_PREV));
   return true;
}

uint32_t frmh_free_start(uint8_t *b, uint32_t heap)
{
   return rd32(b, heap + FR_HEAD);
}

uint32_t frmh_free_end(uint8_t *b, uint32_t heap)
{
   return rd32(b, heap + FR_TAIL);
}

/* -------- unit heap -------- */

#define UN_FIRST 0x40
#define UN_BSIZE 0x44

uint32_t unith_create(uint8_t *b, uint32_t start, uint32_t heap_size, uint32_t block_size,
      uint32_t alignment, uint32_t *start_out, uint32_t *end)
{
   const uint32_t am1 = alignment - 1;
   const uint64_t s = ((uint64_t)start + 3) & ~(uint64_t)3;
   const uint64_t e = ((uint64_t)start + heap_size) & ~(uint64_t)3;
   uint64_t first;
   uint32_t bs, n, i, blk;
   if (s > e || e >= G32)
      return 0;
   first = (s + UNITH_HEADER_SIZE + am1) & ~(uint64_t)am1;
   if (first > e)
      return 0;
   bs = (block_size + am1) & ~am1;
   /* a block holds its link */
   if (bs < 4)
      return 0;
   n = (uint32_t)(e - first) / bs;
   if (n == 0)
      return 0;
   wr32(b, (uint32_t)s + UN_FIRST, (uint32_t)first);
   wr32(b, (uint32_t)s + UN_BSIZE, bs);
   blk = (uint32_t)first;
   for (i = 0; i + 1 < n; i++)
   {
      wr32(b, blk, blk + bs);
      blk += bs;
   }
   wr32(b, blk, 0);
   *start_out = (uint32_t)first;
   *end = (uint32_t)first + n * bs;
   return (uint32_t)s;
}

uint32_t unith_calc_size(uint32_t block_size, uint32_t count, uint32_t alignment)
{
   const uint32_t bs = (block_size + (alignment - 1)) & ~(alignment - 1);
   return count * bs + (alignment - 4) + UNITH_HEADER_SIZE;
}

uint32_t unith_count_free(uint8_t *b, uint32_t heap)
{
   uint32_t n = 0;
   uint32_t blk;
   for (blk = rd32(b, heap + UN_FIRST); blk; blk = rd32(b, blk))
      n++;
   return n;
}

uint32_t unith_alloc(uint8_t *b, uint32_t heap, uint32_t fill)
{
   const uint32_t blk = rd32(b, heap + UN_FIRST);
   const unsigned flags = flags_of(b, heap);
   if (!blk)
      return 0;
   wr32(b, heap + UN_FIRST, rd32(b, blk));
   if (flags & GUEST_HEAP_OPT_CLEAR)
      memset(b + blk, 0, rd32(b, heap + UN_BSIZE));
   else if (flags & GUEST_HEAP_OPT_FILL)
      memset(b + blk, (int)(fill & 0xFF), rd32(b, heap + UN_BSIZE));
   return blk;
}

void unith_free(uint8_t *b, uint32_t heap, uint32_t mem, uint32_t fill)
{
   /* filled before it is linked: the link is the block's first word */
   if (flags_of(b, heap) & GUEST_HEAP_OPT_FILL)
      memset(b + mem, (int)(fill & 0xFF), rd32(b, heap + UN_BSIZE));
   wr32(b, mem, rd32(b, heap + UN_FIRST));
   wr32(b, heap + UN_FIRST, mem);
}

/* -------- block heap -------- */

#define BK_TRACK  0x50
#define BK_HEAD   0x64
#define BK_TAIL   0x68
#define BK_SPARE  0x6C
#define BK_LEFT   0x70

#define TR_START 0x00
#define TR_END   0x04
#define TR_FREE  0x08
#define TR_PREV  0x0C
#define TR_NEXT  0x10
#define TR_SIZE  0x14

#define GROUP_SIZE 0x10

void blkh_init(uint8_t *b, uint32_t heap, uint32_t start, uint32_t end)
{
   const uint32_t t = heap + BK_TRACK;
   wr32(b, t + TR_START, start);
   wr32(b, t + TR_END, end - 1);
   wr32(b, t + TR_FREE, 1);
   wr32(b, t + TR_PREV, 0);
   wr32(b, t + TR_NEXT, 0);
   wr32(b, heap + BK_HEAD, t);
   wr32(b, heap + BK_TAIL, t);
   wr32(b, heap + BK_SPARE, 0);
   wr32(b, heap + BK_LEFT, 0);
}

int32_t blkh_add_tracking(uint8_t *b, uint32_t heap, uint32_t mem, uint32_t size)
{
   uint32_t n, i, t;
   if (!mem || size <= GROUP_SIZE + TR_SIZE)
      return -4;
   n = (size - GROUP_SIZE) / TR_SIZE;
   t = mem + GROUP_SIZE;
   wr32(b, mem, 0);
   wr32(b, mem + 4, 0);
   wr32(b, mem + 8, t);
   wr32(b, mem + 12, n);
   wr32(b, t + TR_PREV, 0);
   for (i = 0; i + 1 < n; i++)
   {
      wr32(b, t + i * TR_SIZE + TR_NEXT, t + (i + 1) * TR_SIZE);
      wr32(b, t + (i + 1) * TR_SIZE + TR_PREV, 0);
   }
   wr32(b, t + (n - 1) * TR_SIZE + TR_NEXT, rd32(b, heap + BK_SPARE));
   wr32(b, heap + BK_SPARE, t);
   wr32(b, heap + BK_LEFT, rd32(b, heap + BK_LEFT) + n);
   return 0;
}

uint32_t blkh_tracking_left(uint8_t *b, uint32_t heap)
{
   return rd32(b, heap + BK_LEFT);
}

/* a spare track (the caller made sure there is one) */
static uint32_t take_track(uint8_t *b, uint32_t heap)
{
   const uint32_t t = rd32(b, heap + BK_SPARE);
   wr32(b, heap + BK_SPARE, rd32(b, t + TR_NEXT));
   wr32(b, t + TR_NEXT, 0);
   wr32(b, heap + BK_LEFT, rd32(b, heap + BK_LEFT) - 1);
   return t;
}

static void give_track(uint8_t *b, uint32_t heap, uint32_t t)
{
   wr32(b, t + TR_NEXT, rd32(b, heap + BK_SPARE));
   wr32(b, heap + BK_SPARE, t);
   wr32(b, heap + BK_LEFT, rd32(b, heap + BK_LEFT) + 1);
}

/* [at, at + size) of the free track t, which holds it, made used */
static bool alloc_at(uint8_t *b, uint32_t heap, uint32_t t, uint32_t at, uint32_t size)
{
   const uint32_t t_start = rd32(b, t + TR_START);
   const uint32_t t_end = rd32(b, t + TR_END);
   const bool prefix = at != t_start;
   const bool suffix = (uint64_t)t_end + 1 != (uint64_t)at + size;
   const uint32_t left = rd32(b, heap + BK_LEFT);
   uint32_t prev = rd32(b, t + TR_PREV);
   if (left < (uint32_t)prefix + (uint32_t)suffix)
      return false;
   if (prefix)
   {
      const uint32_t p = take_track(b, heap);
      wr32(b, p + TR_FREE, 1);
      wr32(b, p + TR_START, t_start);
      wr32(b, p + TR_END, at - 1);
      if (rd32(b, heap + BK_HEAD) == t)
         wr32(b, heap + BK_HEAD, p);
      if (prev)
         wr32(b, prev + TR_NEXT, p);
      wr32(b, p + TR_NEXT, t);
      wr32(b, p + TR_PREV, prev);
      prev = p;
   }
   wr32(b, t + TR_FREE, 0);
   wr32(b, t + TR_START, at);
   wr32(b, t + TR_END, at + size - 1);
   wr32(b, t + TR_PREV, prev);
   if (suffix)
   {
      const uint32_t s = take_track(b, heap);
      const uint32_t next = rd32(b, t + TR_NEXT);
      wr32(b, s + TR_FREE, 1);
      wr32(b, s + TR_START, at + size);
      wr32(b, s + TR_END, t_end);
      wr32(b, s + TR_PREV, t);
      wr32(b, s + TR_NEXT, next);
      if (rd32(b, heap + BK_TAIL) == t)
         wr32(b, heap + BK_TAIL, s);
      if (next)
         wr32(b, next + TR_PREV, s);
      wr32(b, t + TR_NEXT, s);
   }
   memset(b + at, 0, size);
   return true;
}

uint32_t blkh_alloc(uint8_t *b, uint32_t heap, uint32_t size, int32_t alignment)
{
   const bool from_tail = alignment < 0;
   const uint32_t a = alignment == 0 ? 4 : align_abs(alignment);
   const uint64_t mask = align_mask(a);
   uint32_t t = rd32(b, heap + (from_tail ? BK_TAIL : BK_HEAD));
   while (t)
   {
      if (rd32(b, t + TR_FREE) != 0)
      {
         const uint64_t bs = rd32(b, t + TR_START);
         const uint64_t be = (uint64_t)rd32(b, t + TR_END) + 1;
         uint64_t at;
         if (!from_tail)
         {
            at = (bs + (a - 1)) & mask;
            if (at < be && be - at >= size)
               return alloc_at(b, heap, t, (uint32_t)at, size) ? (uint32_t)at : 0;
         }
         else if (size <= be - bs)
         {
            at = (be - size) & mask;
            if (at >= bs)
               return alloc_at(b, heap, t, (uint32_t)at, size) ? (uint32_t)at : 0;
         }
      }
      t = rd32(b, t + (from_tail ? TR_PREV : TR_NEXT));
   }
   return 0;
}

void blkh_free(uint8_t *b, uint32_t heap, uint32_t mem)
{
   uint32_t t, p, n;
   if (mem < rd32(b, heap + HB_START) || mem > rd32(b, heap + HB_END))
      return;
   for (t = rd32(b, heap + BK_HEAD); t; t = rd32(b, t + TR_NEXT))
      if (rd32(b, t + TR_START) == mem)
         break;
   if (!t)
      return;
   wr32(b, t + TR_FREE, 1);
   p = rd32(b, t + TR_PREV);
   if (p && rd32(b, p + TR_FREE) != 0)
   {
      n = rd32(b, t + TR_NEXT);
      wr32(b, p + TR_END, rd32(b, t + TR_END));
      wr32(b, p + TR_NEXT, n);
      if (n)
         wr32(b, n + TR_PREV, p);
      /* the last block merged into the one before */
      if (rd32(b, heap + BK_TAIL) == t)
         wr32(b, heap + BK_TAIL, p);
      give_track(b, heap, t);
      t = p;
   }
   n = rd32(b, t + TR_NEXT);
   if (n && rd32(b, n + TR_FREE) != 0)
   {
      const uint32_t nn = rd32(b, n + TR_NEXT);
      wr32(b, t + TR_END, rd32(b, n + TR_END));
      wr32(b, t + TR_NEXT, nn);
      if (nn)
         wr32(b, nn + TR_PREV, t);
      if (rd32(b, heap + BK_TAIL) == n)
         wr32(b, heap + BK_TAIL, t);
      give_track(b, heap, n);
   }
}

uint32_t blkh_total_free(uint8_t *b, uint32_t heap)
{
   uint32_t total = 0;
   uint32_t t;
   for (t = rd32(b, heap + BK_HEAD); t; t = rd32(b, t + TR_NEXT))
      if (rd32(b, t + TR_FREE) != 0)
         total += rd32(b, t + TR_END) - rd32(b, t + TR_START) + 1;
   return total;
}

uint32_t blkh_allocatable(uint8_t *b, uint32_t heap, int32_t alignment)
{
   const uint32_t a = alignment == 0 ? 4 : align_abs(alignment);
   uint32_t best = 0;
   uint32_t t;
   for (t = rd32(b, heap + BK_HEAD); t; t = rd32(b, t + TR_NEXT))
   {
      uint64_t at;
      uint32_t end;
      if (rd32(b, t + TR_FREE) == 0)
         continue;
      end = rd32(b, t + TR_END);
      at = (((uint64_t)rd32(b, t + TR_START) + (a - 1)) / a) * a;
      if (at <= end && (uint32_t)((uint64_t)end + 1 - at) > best)
         best = (uint32_t)((uint64_t)end + 1 - at);
   }
   return best;
}
