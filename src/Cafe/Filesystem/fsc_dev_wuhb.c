/* A homebrew bundle mounted into the virtual file system (fsc_device.h):
 * read-only, each name read straight into the entry */

#include <string.h>

#include "WUHB/wuhb.h"
#include "fsc_device.h"

typedef struct wuhb_open
{
   fsc_file_t base;
   wuhb_t *wuhb;
   uint32_t entry;
   uint32_t dir_next;  /* the listing's next directory, then */
   uint32_t file_next; /* its next file */
   uint64_t seek;
} wuhb_open_t;

typedef char wuhb_open_fits[sizeof(wuhb_open_t) <= FSC_FILE_STORAGE_SMALL ? 1 : -1];

static uint64_t dev_wuhb_query(fsc_file_t *base, uint32_t id)
{
   wuhb_open_t *f = (wuhb_open_t*)base;
   if (base->type == FSC_TYPE_FILE && id == FSC_QUERY_SIZE)
      return wuhb_file_size(f->wuhb, f->entry);
   return 0; /* read-only */
}

static uint32_t dev_wuhb_read(fsc_file_t *base, void *data, uint32_t size)
{
   wuhb_open_t *f = (wuhb_open_t*)base;
   uint32_t read;
   if (base->type != FSC_TYPE_FILE)
      return 0;
   read = (uint32_t)wuhb_read_file(f->wuhb, f->entry, f->seek, size, data);
   f->seek += read;
   return read;
}

static void dev_wuhb_set_seek(fsc_file_t *f, uint64_t seek)
{
   ((wuhb_open_t*)f)->seek = seek;
}

static uint64_t dev_wuhb_get_seek(fsc_file_t *f)
{
   return f->type == FSC_TYPE_FILE ? ((wuhb_open_t*)f)->seek : 0;
}

static bool dev_wuhb_dir_next(fsc_file_t *base, fsc_dir_entry_t *e)
{
   wuhb_open_t *f = (wuhb_open_t*)base;
   while (f->dir_next != WUHB_ENTRY_EMPTY)
   {
      wuhb_dir_t entry;
      if (!wuhb_dir_entry(f->wuhb, f->dir_next, &entry, e->path, sizeof(e->path)))
      {
         f->dir_next = WUHB_ENTRY_EMPTY;
         break;
      }
      f->dir_next = entry.list_next;
      if (entry.name_size > 0)
      {
         e->is_dir  = true;
         e->is_file = false;
         e->size    = 0;
         return true;
      }
   }
   while (f->file_next != WUHB_ENTRY_EMPTY)
   {
      wuhb_file_t entry;
      if (!wuhb_file_entry(f->wuhb, f->file_next, &entry, e->path, sizeof(e->path)))
      {
         f->file_next = WUHB_ENTRY_EMPTY;
         break;
      }
      f->file_next = entry.list_next;
      if (entry.name_size > 0)
      {
         e->is_dir  = false;
         e->is_file = true;
         e->size    = (uint32_t)entry.size;
         return true;
      }
   }
   return false;
}

static void dev_wuhb_close(fsc_file_t *f)
{
   (void)f;
}

static const fsc_file_ops_t s_wuhb_file_ops = {
   dev_wuhb_query, dev_wuhb_read, NULL, dev_wuhb_set_seek, dev_wuhb_get_seek, NULL,
   dev_wuhb_dir_next, NULL, dev_wuhb_close
};

static bool dev_wuhb_open(void *ctx, const char *path, size_t len, unsigned access,
      int32_t *status, void *storage)
{
   wuhb_t *wuhb   = (wuhb_t*)ctx;
   wuhb_open_t *f = (wuhb_open_t*)storage;
   uint32_t entry = WUHB_ENTRY_EMPTY;
   bool is_file   = false;
   /* the path looked up where it lies: nothing allocated */
   if (access & FSC_ACCESS_OPEN_DIR)
      entry = wuhb_lookup(wuhb, path, len, false);
   if (entry == WUHB_ENTRY_EMPTY && (access & FSC_ACCESS_OPEN_FILE))
   {
      entry   = wuhb_lookup(wuhb, path, len, true);
      is_file = true;
   }
   if (entry == WUHB_ENTRY_EMPTY)
   {
      *status = FSC_STATUS_FILE_NOT_FOUND;
      return false;
   }
   f->base.ops  = &s_wuhb_file_ops;
   f->base.type = is_file ? FSC_TYPE_FILE : FSC_TYPE_DIRECTORY;
   f->wuhb      = wuhb;
   f->entry     = entry;
   f->seek      = 0;
   f->dir_next  = WUHB_ENTRY_EMPTY;
   f->file_next = WUHB_ENTRY_EMPTY;
   if (!is_file)
   {
      wuhb_dir_t dir;
      if (wuhb_dir_entry(wuhb, entry, &dir, NULL, 0))
      {
         f->dir_next  = dir.dir_list_head;
         f->file_next = dir.file_list_head;
      }
   }
   *status = FSC_STATUS_OK;
   return true;
}

const fsc_device_ops_t fsc_dev_wuhb = { FSC_FILE_STORAGE_SMALL, dev_wuhb_open, NULL, NULL, NULL };
