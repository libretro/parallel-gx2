/* A host folder mounted into the virtual file system (fsc_device.h),
 * over host_fs.c and libretro-common's VFS */

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <string.h>
#ifdef _MSC_VER
#include <compat/msvc.h>
#endif

#include <file/file_path.h>
#include <streams/file_stream.h>

#include "host_fs.h"
#include "fsc_device.h"

typedef struct host_file
{
   fsc_file_t base;
   host_fs_node_t *node;
} host_file_t;

typedef char host_file_fits[sizeof(host_file_t) <= FSC_FILE_STORAGE_SMALL ? 1 : -1];

static uint64_t host_query(fsc_file_t *f, uint32_t id)
{
   host_fs_node_t *n = ((host_file_t*)f)->node;
   if (id == FSC_QUERY_SIZE)
   {
      const uint64_t size = host_fs_size(n);
      /* files of 4 GiB and more are not the Wii U's */
      return size > 0xFFFFFFFFu ? 0xFFFFFFFFu : size;
   }
   if (id == FSC_QUERY_WRITEABLE && !host_fs_is_dir(n))
      return host_fs_writable(n);
   return 0;
}

static uint32_t host_read(fsc_file_t *f, void *data, uint32_t size)
{
   return host_fs_read(((host_file_t*)f)->node, data, size);
}

static uint32_t host_write(fsc_file_t *f, const void *data, uint32_t size)
{
   return host_fs_write(((host_file_t*)f)->node, data, size);
}

static void host_set_seek(fsc_file_t *f, uint64_t seek)
{
   host_fs_seek(((host_file_t*)f)->node, seek);
}

static uint64_t host_get_seek(fsc_file_t *f)
{
   return host_fs_tell(((host_file_t*)f)->node);
}

static void host_set_length(fsc_file_t *f, uint64_t end)
{
   host_fs_node_t *n = ((host_file_t*)f)->node;
   char line[96];
   if (host_fs_is_dir(n) || host_fs_set_length(n, end))
      return;
   sprintf(line, "fscSetFileLength: Failed to set size to 0x%lx%08lx",
         (unsigned long)(end >> 32), (unsigned long)(end & 0xFFFFFFFFu));
   fsc_dev_log(line);
}

static bool host_dir_next(fsc_file_t *f, fsc_dir_entry_t *e)
{
   bool is_dir = false, failed = false;
   uint64_t size = 0;
   /* the name and type as the directory read gave them: nothing allocated */
   const bool any = host_fs_dir_next(((host_file_t*)f)->node, e->path,
         sizeof(e->path), &is_dir, &size, &failed);
   if (failed)
      fsc_dev_log("Failed to iterate directory");
   if (!any)
      return false;
   e->is_dir  = is_dir;
   e->is_file = !is_dir;
   e->size    = (uint32_t)size;
   return true;
}

static void host_flush(fsc_file_t *f)
{
   /* only a file opened to be written holds anything */
   host_fs_flush(((host_file_t*)f)->node);
}

static void host_close(fsc_file_t *f)
{
   host_fs_close(((host_file_t*)f)->node);
}

static const fsc_file_ops_t s_host_file_ops = {
   host_query, host_read, host_write, host_set_seek, host_get_seek,
   host_set_length, host_dir_next, host_flush, host_close
};

static bool host_open(void *ctx, const char *path, size_t len, unsigned access,
      int32_t *status, void *storage)
{
   host_file_t *f = (host_file_t*)storage;
   unsigned flags = 0;
   bool create_failed = false;
   host_fs_node_t *n;
   (void)ctx;
   (void)len;
   if (access & FSC_ACCESS_OPEN_FILE)
      flags |= HOST_FS_OPEN_FILE;
   if (access & FSC_ACCESS_OPEN_DIR)
      flags |= HOST_FS_OPEN_DIR;
   if (access & FSC_ACCESS_WRITE)
      flags |= HOST_FS_WRITE;
   if (access & FSC_ACCESS_ALLOW_CREATE)
      flags |= HOST_FS_ALLOW_CREATE;
   else if (access & FSC_ACCESS_ALWAYS_CREATE)
      flags |= HOST_FS_ALWAYS_CREATE;
   n = host_fs_open(path, flags, &create_failed);
   if (create_failed)
   {
      char line[300];
      snprintf(line, sizeof(line), "FSC: File create failed for %s", path);
      fsc_dev_log(line);
   }
   if (!n)
   {
      *status = FSC_STATUS_FILE_NOT_FOUND;
      return false;
   }
   f->base.ops  = &s_host_file_ops;
   f->base.type = host_fs_is_dir(n) ? FSC_TYPE_DIRECTORY : FSC_TYPE_FILE;
   f->node      = n;
   *status      = FSC_STATUS_OK;
   return true;
}

static bool host_create_dir(void *ctx, const char *path, int32_t *status)
{
   (void)ctx;
   if (path_is_valid(path))
   {
      char line[300];
      if (!path_is_directory(path))
      {
         snprintf(line, sizeof(line), "CreateDir: %s already exists but is not a directory", path);
         fsc_dev_log(line);
      }
      *status = FSC_STATUS_ALREADY_EXISTS;
      return false;
   }
   if (!path_mkdir(path))
   {
      char line[300];
      snprintf(line, sizeof(line), "CreateDir: Failed to create %s", path);
      fsc_dev_log(line);
   }
   *status = FSC_STATUS_OK;
   return true;
}

static bool host_remove(void *ctx, const char *path, int32_t *status)
{
   (void)ctx;
   *status = FSC_STATUS_OK;
   if (!path_is_valid(path))
   {
      *status = FSC_STATUS_FILE_NOT_FOUND;
      return false;
   }
   /* a directory that is not empty, say: reported as not there */
   if (filestream_delete(path) != 0)
      *status = FSC_STATUS_FILE_NOT_FOUND;
   return true;
}

static bool host_rename(void *ctx, const char *src, const char *dst, int32_t *status)
{
   (void)ctx;
   *status = FSC_STATUS_OK;
   if (!path_is_valid(src))
   {
      *status = FSC_STATUS_FILE_NOT_FOUND;
      return false;
   }
   filestream_rename(src, dst);
   return true;
}

const fsc_device_ops_t fsc_dev_host = {
   FSC_FILE_STORAGE_SMALL, host_open, host_create_dir, host_remove, host_rename
};
