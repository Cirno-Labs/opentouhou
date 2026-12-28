#pragma once

#include "tests/test_dir.h"
#include "th01/assets/loaders/stage_assets.h"

#include "core/base/memory.h"
#include "core/vfs.h"

// Loads group id from the first size bytes of a STAGE?.DAT that it writes
// into the test directory "stage group".
static inline RESULT Th01Test_LoadGroup(
    const uint8_t *const bytes, const size_t size, const uint8_t id,
    const ALLOCATOR *const allocator, STAGE_GROUP *const out)
{
    char *const directory = TestDir_Prepare("stage group");
    char name[] = "STAGE0.DAT";
    name[5] = (char)('0' + id % 10);
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, bytes, size);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    RESULT result = Vfs_MountDir(files, "", directory, 0, false);
    if (IS_OK(result)) {
        result = StageAssets_LoadGroup(files, id, allocator, out);
    }
    Vfs_Destroy(files);
    Mem_Free(path);
    Mem_Free(directory);
    return result;
}
