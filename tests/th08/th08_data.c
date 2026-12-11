#include "tests/th08/th08_data.h"

#include "tests/pbgz_builder.h"
#include "th08/data.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/null.h"
#include "core/io/writer.h"

#include <SDL3/SDL.h>
#include <string.h>

void Th08Data_WriteArchive(
    const char *const directory, const TH08_DATA_FILE *const files,
    const int32_t count)
{
    PBGZ_BUILDER_FILE *const entries =
        Mem_Alloc((size_t)count * sizeof(*entries) + 1);
    for (int32_t i = 0; i < count; i++) {
        entries[i] = (PBGZ_BUILDER_FILE) {
            .name = files[i].name,
            .data = (const uint8_t *)files[i].content,
            .size = strlen(files[i].content),
        };
    }
    size_t size;
    uint8_t *const bytes = PbgzBuilder_Build(entries, count, 0, &size);
    Mem_Free(entries);
    Th08Data_WriteFile(directory, "th08.dat", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

void Th08Data_WriteMusic(
    const char *const directory, const void *const pcm, const size_t size)
{
    WRITER out;
    Writer_OpenBuffer(&out, &g_HeapAllocator, nullptr);
    Writer_WriteBytes(&out, "ZWAV", 4);
    Writer_WriteU32(&out, 1);
    Writer_WriteU32(&out, 0x800);
    Writer_WriteU32(&out, 0);
    Writer_WriteBytes(&out, pcm, size);
    size_t total;
    uint8_t *const bytes = Writer_TakeBuffer(&out, &total);
    Result_Ignore(Writer_Close(&out));
    Th08Data_WriteFile(directory, "thbgm.dat", bytes, total);
    Allocator_Free(&g_HeapAllocator, bytes, total);
}

void Th08Data_WriteFile(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = Str_Format("%s/%s", directory, name);
    if (!SDL_SaveFile(path, data, size)) {
        LOG_FATAL("cannot create %s: %s", path, SDL_GetError());
    }
    Mem_Free(path);
}

void Th08Data_OpenFiles(const char *const directory)
{
    ASSERT(Result_Ignore(NullHost_OpenFiles(directory, directory)));
}

RESULT Th08Data_Mount(const char *const directory)
{
    Th08Data_OpenFiles(directory);
    return Data_Mount();
}

void Th08Data_Unmount(void)
{
    Data_SetPatches(nullptr);
    NullHost_CloseFiles();
}
