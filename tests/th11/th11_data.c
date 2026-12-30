#include "tests/th11/th11_data.h"

#include "tests/test.h"
#include "tests/tha1_builder.h"
#include "th11/data.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/null.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Returns the folder of the retail data that $TH11_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH11_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH11_DATA names no folder of th11 1.00a");
    }
    return dir;
}

RESULT Th11Data_OpenRetailArchive(READER *const reader)
{
    const char *const directory = M_GetRetailDir();
    char path[1024];
    snprintf(path, sizeof(path), "%s/th11.dat", directory);
    return Reader_OpenFile(reader, path);
}

RESULT Th11Data_MountRetail(void)
{
    const char *const directory = M_GetRetailDir();
    MUST(NullHost_OpenFiles(directory, nullptr));
    const RESULT result = Data_Mount();
    if (!IS_OK(result)) {
        NullHost_CloseFiles();
    }
    return result;
}

void Th11Data_WriteArchive(
    const char *const directory, const TH11_DATA_FILE *const files,
    const int32_t count)
{
    THA1_BUILDER_FILE *const entries =
        Mem_Alloc((size_t)count * sizeof(*entries) + 1);
    for (int32_t i = 0; i < count; i++) {
        entries[i] = (THA1_BUILDER_FILE) {
            .name = files[i].name,
            .data = (const uint8_t *)files[i].content,
            .size = strlen(files[i].content),
        };
    }
    size_t size = 0;
    uint8_t *const bytes =
        Tha1Builder_Build(entries, count, g_DataFormat.context, &size);
    Mem_Free(entries);
    Th11Data_WriteFile(directory, "th11.dat", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

void Th11Data_WriteFile(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = Str_Format("%s/%s", directory, name);
    if (!SDL_SaveFile(path, data, size)) {
        LOG_FATAL("cannot create %s: %s", path, SDL_GetError());
    }
    Mem_Free(path);
}

void Th11Data_OpenFiles(const char *const directory)
{
    ASSERT(Result_Ignore(NullHost_OpenFiles(directory, directory)));
}

RESULT Th11Data_Mount(const char *const directory)
{
    Th11Data_OpenFiles(directory);
    return Data_Mount();
}

void Th11Data_Unmount(void)
{
    NullHost_CloseFiles();
}
