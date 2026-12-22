#ifndef CAFE_FILESYSTEM_FSC_DEVICE_H
#define CAFE_FILESYSTEM_FSC_DEVICE_H

/* The devices the virtual file system (fsc.cpp) mounts: a host folder
 * (fsc_dev_host.c), a disc image or a title's content through its FST
 * (fsc_dev_wud.c), a Wii U archive (fsc_dev_wua.c) and a homebrew bundle
 * (fsc_dev_wuhb.c). C89.
 *
 * A device opens a file or directory into storage the caller gives it, as
 * many octets as the device says, 16-aligned, so that opening one
 * allocates nothing; what it opens is reached through the ops at its
 * start. */

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define FSC_TYPE_INVALID   (0)
#define FSC_TYPE_FILE      (1)
#define FSC_TYPE_DIRECTORY (2)

#define FSC_QUERY_SIZE      (1) /* file size, 0 for directories */
#define FSC_QUERY_WRITEABLE (2) /* non-zero if file is writeable, else 0 */

#define FSC_STATUS_UNDEFINED      (-1)
#define FSC_STATUS_OK             (0)
#define FSC_STATUS_INVALID_PATH   (1)
#define FSC_STATUS_FILE_NOT_FOUND (2)
#define FSC_STATUS_ALREADY_EXISTS (3)

#define FSC_MAX_DIR_NAME_LENGTH (256)

/* FSC_ACCESS_FLAG's bits */
#define FSC_ACCESS_READ          0x01u
#define FSC_ACCESS_WRITE         0x02u
#define FSC_ACCESS_ALLOW_CREATE  0x04u /* the file made if it is not there */
#define FSC_ACCESS_ALWAYS_CREATE 0x08u /* the file made anew */
#define FSC_ACCESS_OPEN_DIR      0x10u
#define FSC_ACCESS_OPEN_FILE     0x20u
#define FSC_ACCESS_APPEND        0x40u

/* laid out as FSCDirEntry (fsc.h) */
typedef struct fsc_dir_entry
{
   char path[FSC_MAX_DIR_NAME_LENGTH];
   bool is_dir;
   bool is_file;
   uint32_t size;
} fsc_dir_entry_t;

typedef struct fsc_file fsc_file_t;

typedef struct fsc_file_ops
{
   uint64_t (*query)(fsc_file_t *f, uint32_t id);
   uint32_t (*read)(fsc_file_t *f, void *data, uint32_t size);
   /* NULL where the device is read-only */
   uint32_t (*write)(fsc_file_t *f, const void *data, uint32_t size);
   void (*set_seek)(fsc_file_t *f, uint64_t seek);
   uint64_t (*get_seek)(fsc_file_t *f);
   /* NULL where the device is read-only */
   void (*set_length)(fsc_file_t *f, uint64_t end);
   bool (*dir_next)(fsc_file_t *f, fsc_dir_entry_t *entry);
   /* NULL where there is nothing to hand the host */
   void (*flush)(fsc_file_t *f);
   /* what it holds let go; the storage is the caller's */
   void (*close)(fsc_file_t *f);
} fsc_file_ops_t;

struct fsc_file
{
   const fsc_file_ops_t *ops;
   int32_t type;
};

/* what the devices ask for: the archive's listing holds a path */
#define FSC_FILE_STORAGE_SMALL 128
#define FSC_FILE_STORAGE_LARGE 1152

typedef struct fsc_device_ops
{
   /* the octets open is given: at most FSC_FILE_STORAGE_LARGE */
   unsigned storage;
   /* path len octets, NUL after them; true and *status FSC_STATUS_OK with a
    * file opened into storage, else false and the reason */
   bool (*open)(void *ctx, const char *path, size_t len, unsigned access,
         int32_t *status, void *storage);
   /* NULL where the device cannot */
   bool (*create_dir)(void *ctx, const char *path, int32_t *status);
   bool (*remove)(void *ctx, const char *path, int32_t *status);
   bool (*rename)(void *ctx, const char *src, const char *dst, int32_t *status);
} fsc_device_ops_t;

/* ctx: none */
extern const fsc_device_ops_t fsc_dev_host;
/* ctx: a struct fst_volume (FST/fst_volume.h) */
extern const fsc_device_ops_t fsc_dev_wud;
/* ctx: a zarchive_t (zarchive.h) */
extern const fsc_device_ops_t fsc_dev_wua;
/* ctx: a wuhb_t (WUHB/wuhb.h) */
extern const fsc_device_ops_t fsc_dev_wuhb;

/* A line for the log, from a device (fscDevices.cpp, or the test's own) */
void fsc_dev_log(const char *line);

RETRO_END_DECLS

#endif
