#include "tests/th095/th095_data.h"

#include "tests/tha1_builder.h"
#include "th095/data.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/null.h"

#include <SDL3/SDL.h>
#include <string.h>

void Th095Data_WriteArchive(
    const char *const directory, const TH095_DATA_FILE *const files,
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
    Th095Data_WriteFile(directory, "th095.dat", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

void Th095Data_WriteFile(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = Str_Format("%s/%s", directory, name);
    if (!SDL_SaveFile(path, data, size)) {
        LOG_FATAL("cannot create %s: %s", path, SDL_GetError());
    }
    Mem_Free(path);
}

void Th095Data_OpenFiles(const char *const directory)
{
    ASSERT(Result_Ignore(NullHost_OpenFiles(directory, directory)));
}

RESULT Th095Data_Mount(const char *const directory)
{
    Th095Data_OpenFiles(directory);
    return Data_Mount();
}

void Th095Data_Unmount(void)
{
    NullHost_CloseFiles();
}
