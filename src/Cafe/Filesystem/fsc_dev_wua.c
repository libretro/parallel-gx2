/* A Wii U archive mounted into the virtual file system (fsc_device.h):
 * read-only, a directory listed a name at a time as it is iterated */

#include <string.h>

#include "zarchive.h"
#include "fsc_device.h"

typedef struct wua_file
{
   fsc_file_t base;
   const zarchive_t *ar;
   zar_file_t node;
   uint32_t seek;
   bool listing;
   zarchive_dir_t dir;
} wua_file_t;

typedef char wua_file_fits[sizeof(wua_file_t) <= FSC_FILE_STORAGE_LARGE ? 1 : -1];

static uint64_t wua_query(fsc_file_t *f, uint32_t id)
{
   if (f->type == FSC_TYPE_FILE && id == FSC_QUERY_SIZE)
      return (uint32_t)((wua_file_t*)f)->node.size;
   return 0; /* read-only */
}

static uint32_t wua_read(fsc_file_t *base, void *data, uint32_t size)
{
   wua_file_t *f = (wua_file_t*)base;
   uint32_t left, read;
   if (base->type != FSC_TYPE_FILE)
      return 0;
   left = (uint32_t)f->node.size - f->seek;
   if (size > left)
      size = left;
   read = (uint32_t)zarchive_read(f->ar, &f->node, f->seek, data, size);
   f->seek += read;
   return read;
}

static void wua_set_seek(fsc_file_t *f, uint64_t seek)
{
   if (f->type == FSC_TYPE_FILE)
      ((wua_file_t*)f)->seek = (uint32_t)seek;
}

static uint64_t wua_get_seek(fsc_file_t *f)
{
   return f->type == FSC_TYPE_FILE ? ((wua_file_t*)f)->seek : 0;
}

static bool wua_dir_next(fsc_file_t *base, fsc_dir_entry_t *e)
{
   wua_file_t *f = (wua_file_t*)base;
   const char *name;
   size_t len;
   zar_file_t node;
   if (base->type != FSC_TYPE_DIRECTORY || !f->listing)
      return false;
   if (!zarchive_dir_next(&f->dir, &name, &len, &node))
      return false;
   e->is_dir  = node.dir ? true : false;
   e->is_file = !e->is_dir;
   e->size    = node.dir ? 0 : (uint32_t)node.size;
   /* cut to fit, and ended */
   if (len > sizeof(e->path) - 1)
      len = sizeof(e->path) - 1;
   memcpy(e->path, name, len);
   memset(e->path + len, 0, sizeof(e->path) - len);
   return true;
}

static void wua_close(fsc_file_t *base)
{
   wua_file_t *f = (wua_file_t*)base;
   if (base->type == FSC_TYPE_DIRECTORY)
      zarchive_dir_close(&f->dir);
}

static const fsc_file_ops_t s_wua_file_ops = {
   wua_query, wua_read, NULL, wua_set_seek, wua_get_seek, NULL,
   wua_dir_next, NULL, wua_close
};

static bool wua_open(void *ctx, const char *path, size_t len, unsigned access,
      int32_t *status, void *storage)
{
   const zarchive_t *ar = (const zarchive_t*)ctx;
   wua_file_t *f        = (wua_file_t*)storage;
   zar_file_t node;
   if (!zarchive_lookup(ar, path, len, &node)
         || !(access & (node.dir ? FSC_ACCESS_OPEN_DIR : FSC_ACCESS_OPEN_FILE)))
   {
      *status = FSC_STATUS_FILE_NOT_FOUND;
      return false;
   }
   memset(f, 0, sizeof(*f));
   f->base.ops  = &s_wua_file_ops;
   f->base.type = node.dir ? FSC_TYPE_DIRECTORY : FSC_TYPE_FILE;
   f->ar        = ar;
   f->node      = node;
   if (node.dir)
      f->listing = zarchive_dir_open(ar, &f->dir, path, len);
   *status = FSC_STATUS_OK;
   return true;
}

const fsc_device_ops_t fsc_dev_wua = { FSC_FILE_STORAGE_LARGE, wua_open, NULL, NULL, NULL };
