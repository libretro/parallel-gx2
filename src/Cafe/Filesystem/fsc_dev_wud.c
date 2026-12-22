/* A disc image's or a title's content through its FST, mounted into the
 * virtual file system (fsc_device.h): read-only */

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <string.h>
#ifdef _MSC_VER
#include <compat/msvc.h>
#endif

#include "FST/fst_volume.h"
#include "FST/fst_table.h"
#include "fsc_device.h"

typedef struct wud_file
{
   fsc_file_t base;
   fst_volume_t *vol;
   uint32_t entry;    /* a file's */
   uint32_t seek;
   fst_table_dir_t dir;
} wud_file_t;

typedef char wud_file_fits[sizeof(wud_file_t) <= FSC_FILE_STORAGE_SMALL ? 1 : -1];

static uint32_t wud_size(wud_file_t *f)
{
   fst_table_file_t file;
   if (!fst_table_file(fst_volume_table(f->vol), f->entry, &file))
      return 0;
   return file.size;
}

static uint64_t wud_query(fsc_file_t *f, uint32_t id)
{
   if (f->type == FSC_TYPE_FILE && id == FSC_QUERY_SIZE)
      return wud_size((wud_file_t*)f);
   return 0; /* read-only */
}

/* what the volume's read reports, as the log has it */
static void wud_report(const fst_volume_error_t *err)
{
   char line[96];
   switch (err->kind)
   {
      case FST_VOLUME_READ_OK:
      case FST_VOLUME_READ_MODE:
         return;
      case FST_VOLUME_READ_IV:
         fsc_dev_log("Failed to read IV for raw FST block");
         return;
      case FST_VOLUME_READ_RAW:
         fsc_dev_log("Failed to read raw FST block");
         return;
      case FST_VOLUME_READ_RAW_HASH:
         fsc_dev_log("FST: Raw section hash mismatch");
         return;
      case FST_VOLUME_READ_HASHED:
         fsc_dev_log("Failed to read hashed FST block");
         return;
      case FST_VOLUME_READ_H0:
         snprintf(line, sizeof(line),
               "FST: Hash H0 mismatch in hashed block (section %u index %u)",
               (unsigned)err->cluster, (unsigned)err->block);
         fsc_dev_log(line);
         return;
      default:
         break;
   }
   fsc_dev_log("FST: no memory to read with");
}

static uint32_t wud_read(fsc_file_t *base, void *data, uint32_t size)
{
   wud_file_t *f = (wud_file_t*)base;
   fst_volume_error_t err;
   uint32_t left, read;
   if (base->type != FSC_TYPE_FILE)
      return 0;
   left = wud_size(f) - f->seek;
   if (size > left)
      size = left;
   read = fst_volume_read(f->vol, f->entry, f->seek, size, data, &err);
   wud_report(&err);
   f->seek += read;
   return read;
}

static void wud_set_seek(fsc_file_t *f, uint64_t seek)
{
   if (f->type == FSC_TYPE_FILE)
      ((wud_file_t*)f)->seek = (uint32_t)seek;
}

static uint64_t wud_get_seek(fsc_file_t *f)
{
   return f->type == FSC_TYPE_FILE ? ((wud_file_t*)f)->seek : 0;
}

static bool wud_dir_next(fsc_file_t *base, fsc_dir_entry_t *e)
{
   wud_file_t *f           = (wud_file_t*)base;
   const fst_table_t *table;
   const char *name;
   uint32_t entry;
   size_t n;
   if (base->type != FSC_TYPE_DIRECTORY)
      return false;
   table = fst_volume_table(f->vol);
   /* Entries with the link flag are not in this volume: an update's FST
    * lists the base title's files and folders too, flagged as links, and
    * opening one fails (wud_open refuses them). Listing them anyway made
    * anything that walks a mounted update - installing it into mlc01,
    * converting it to .wua - stop at the first one with "could not read
    * the title" (#23). They are left out, as they are not part of the
    * update's own content. */
   do
   {
      if ((entry = fst_table_dir_next(table, &f->dir)) == FST_TABLE_NONE)
         return false;
   } while (fst_table_is_link(table, entry));
   e->is_dir = fst_table_is_dir(table, entry);
   e->is_file = !e->is_dir;
   e->size   = 0;
   if (!e->is_dir)
   {
      fst_table_file_t file;
      if (fst_table_file(table, entry, &file))
         e->size = file.size;
   }
   name = fst_table_name(table, entry);
   n    = name ? strlen(name) : 0;
   if (n > sizeof(e->path) - 1)
      n = sizeof(e->path) - 1;
   memset(e->path, 0, sizeof(e->path));
   memcpy(e->path, name ? name : "", n);
   return true;
}

static void wud_close(fsc_file_t *f)
{
   (void)f;
}

static const fsc_file_ops_t s_wud_file_ops = {
   wud_query, wud_read, NULL, wud_set_seek, wud_get_seek, NULL,
   wud_dir_next, NULL, wud_close
};

static bool wud_open(void *ctx, const char *path, size_t len, unsigned access,
      int32_t *status, void *storage)
{
   fst_volume_t *vol        = (fst_volume_t*)ctx;
   const fst_table_t *table = fst_volume_table(vol);
   wud_file_t *f            = (wud_file_t*)storage;
   uint32_t entry;
   f->base.ops = &s_wud_file_ops;
   f->vol      = vol;
   f->seek     = 0;
   f->entry    = FST_TABLE_NONE;
   /* writing to an FST is never allowed */
   if (access & FSC_ACCESS_OPEN_FILE)
   {
      entry = fst_table_lookup(table, path, len, true);
      if (entry != FST_TABLE_NONE && !fst_table_is_link(table, entry))
      {
         f->base.type = FSC_TYPE_FILE;
         f->entry     = entry;
         *status      = FSC_STATUS_OK;
         return true;
      }
   }
   if (access & FSC_ACCESS_OPEN_DIR)
   {
      entry = fst_table_lookup(table, path, len, false);
      if (entry != FST_TABLE_NONE && !fst_table_is_link(table, entry)
            && fst_table_dir_open(table, entry, &f->dir))
      {
         f->base.type = FSC_TYPE_DIRECTORY;
         *status      = FSC_STATUS_OK;
         return true;
      }
   }
   *status = FSC_STATUS_FILE_NOT_FOUND;
   return false;
}

const fsc_device_ops_t fsc_dev_wud = { FSC_FILE_STORAGE_SMALL, wud_open, NULL, NULL, NULL };
