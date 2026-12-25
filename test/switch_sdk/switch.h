/* As much of libnx and libounce as the core's memory asks for, for the Linux
 * machine a test runs on (switch_sdk.c has the functions). C89. */
#ifndef TEST_SWITCH_SDK_SWITCH_H
#define TEST_SWITCH_SDK_SWITCH_H

#include <stddef.h>
#include <stdint.h>
#include <boolean.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t Result;
typedef uint32_t Handle;
typedef int Mutex;
typedef struct VirtmemReservation VirtmemReservation;
typedef enum { JitType_SetProcessMemoryPermission, JitType_CodeMemory } JitType;
typedef struct
{
   JitType type;
   size_t size;
   void *src_addr, *rx_addr, *rw_addr;
} Jit;
typedef enum { Perm_None = 0, Perm_R = 1, Perm_W = 2, Perm_Rw = 3 } Permission;

#define R_SUCCEEDED(rc) ((rc) == 0)
#define R_FAILED(rc)    ((rc) != 0)
#define jitGetRxAddr(j) ((j)->rx_addr)
#define jitGetRwAddr(j) ((j)->rw_addr)

Result jitCreate(Jit *jit, size_t size);
Result jitClose(Jit *jit);
void armDCacheFlush(void *at, size_t size);
void armICacheInvalidate(void *at, size_t size);

void mutexLock(Mutex *m);
void mutexUnlock(Mutex *m);

void virtmemLock(void);
void virtmemUnlock(void);
void *virtmemFindAslr(size_t size, size_t guard);
VirtmemReservation *virtmemAddReservation(void *at, size_t size);
void virtmemRemoveReservation(VirtmemReservation *rv);

Result svcCreateTransferMemory(Handle *out, void *at, size_t size, uint32_t perm);
Result svcMapTransferMemory(Handle handle, void *at, size_t size, uint32_t perm);
Result svcUnmapTransferMemory(Handle handle, void *at, size_t size);
Result svcCloseHandle(Handle handle);

/* the test's: how many transfer memories there are, and code regions */
int switch_sdk_transfers(void);
int switch_sdk_jits(void);

#ifdef __cplusplus
}
#endif

#endif
