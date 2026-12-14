#include "tests/th09/th09_data.h"

#include "tests/pbgz_builder.h"
#include "th09/data.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/null.h"
#include "core/io/writer.h"
#include "core/math/common.h"

#include <SDL3/SDL.h>
#include <string.h>

void Th09Data_WriteArchive(
    const char *const directory, const TH09_DATA_FILE *const files,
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
    Th09Data_WriteFile(directory, "th09.dat", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

void Th09Data_WriteMusic(
    const char *const directory, const void *const pcm, const size_t size)
{
    WRITER out;
    Writer_OpenBuffer(&out, &g_HeapAllocator, nullptr);
    Writer_WriteBytes(&out, "ZWAV", 4);
    Writer_WriteU32(&out, 1);
    Writer_WriteU32(&out, 0x900);
    Writer_WriteU32(&out, 0);
    Writer_WriteBytes(&out, pcm, size);
    size_t total;
    uint8_t *const bytes = Writer_TakeBuffer(&out, &total);
    Result_Ignore(Writer_Close(&out));
    Th09Data_WriteFile(directory, "thbgm.dat", bytes, total);
    Allocator_Free(&g_HeapAllocator, bytes, total);
}

void Th09Data_WriteFile(
    const char *const directory, const char *const name, const void *const data,
    const size_t size)
{
    char *const path = Str_Format("%s/%s", directory, name);
    if (!SDL_SaveFile(path, data, size)) {
        LOG_FATAL("cannot create %s: %s", path, SDL_GetError());
    }
    Mem_Free(path);
}

// The header, the two table entries, and each table's shot and the shot
// whose frame of -1 ends it.
#define M_SHT_HEADER_SIZE 0x42c
#define M_SHT_SHOT_SIZE 0x38
#define M_SHT_TABLE_COUNT 2

void Th09Data_WriteSht(const char *const directory, const char *const name)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Writer_WriteU16(&writer, 0);
    Writer_WriteU16(&writer, M_SHT_TABLE_COUNT);
    Writer_WriteF32(&writer, TH09_DATA_SHT_HITBOX);
    Writer_WriteF32(&writer, TH09_DATA_SHT_GRAZE);
    Writer_WriteF32(&writer, 0.0f);
    Writer_WriteF32(&writer, TH09_DATA_SHT_NEAR);
    Writer_WriteF32(&writer, TH09_DATA_SHT_SPEED);
    Writer_WriteF32(&writer, TH09_DATA_SHT_SPEED_FOCUSED);
    Writer_WriteF32(&writer, 0.0f);
    Writer_WriteF32(&writer, 0.0f);
    Writer_WriteF32(&writer, 1.0f); // the charge per frame
    Writer_WriteF32(&writer, 60.0f); // the frames of a charged attack
    while (Writer_Tell(&writer) < M_SHT_HEADER_SIZE) {
        Writer_WriteU8(&writer, 0);
    }
    const uint32_t tables = M_SHT_HEADER_SIZE + M_SHT_TABLE_COUNT * 8;
    for (uint32_t i = 0; i < M_SHT_TABLE_COUNT; i++) {
        Writer_WriteU32(&writer, tables + i * 2 * M_SHT_SHOT_SIZE);
        Writer_WriteU32(&writer, 1);
    }
    for (int32_t i = 0; i < M_SHT_TABLE_COUNT; i++) {
        Writer_WriteI16(&writer, 0); // the frame
        Writer_WriteU16(&writer, 0);
        Writer_WriteF32(&writer, 0.0f); // the offset
        Writer_WriteF32(&writer, 0.0f);
        Writer_WriteF32(&writer, 8.0f); // the size
        Writer_WriteF32(&writer, 8.0f);
        Writer_WriteF32(&writer, -MATH_HALF_PI); // the angle
        Writer_WriteF32(&writer, 8.0f); // the speed
        Writer_WriteI16(&writer, TH09_DATA_SHT_DAMAGE);
        Writer_WriteU16(&writer, 0);
        Writer_WriteI16(&writer, 0); // from the player
        Writer_WriteI16(&writer, 0); // the type
        Writer_WriteI16(&writer, 0); // the script
        Writer_WriteI16(&writer, -1); // no sound
        for (int32_t k = 0; k < 4; k++) {
            Writer_WriteU32(&writer, 0); // the callbacks
        }
        Writer_WriteI16(&writer, -1);
        for (int32_t k = 2; k < M_SHT_SHOT_SIZE; k++) {
            Writer_WriteU8(&writer, 0);
        }
    }
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th09Data_WriteFile(directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

void Th09Data_OpenFiles(const char *const directory)
{
    ASSERT(Result_Ignore(NullHost_OpenFiles(directory, directory)));
}

void Th09Data_WriteMsg(
    const char *const directory, const char *const name,
    const TH09_DATA_MSG_SCRIPT *const scripts, const int32_t count)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Writer_WriteI32(&writer, count);
    uint32_t offset = 4 + (uint32_t)count * 8;
    for (int32_t i = 0; i < count; i++) {
        Writer_WriteU32(&writer, scripts[i].size == 0 ? 0 : offset);
        Writer_WriteI32(&writer, scripts[i].weight);
        offset += (uint32_t)scripts[i].size;
    }
    for (int32_t i = 0; i < count; i++) {
        Writer_WriteBytes(&writer, scripts[i].bytes, scripts[i].size);
    }
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th09Data_WriteFile(directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

RESULT Th09Data_Mount(const char *const directory)
{
    Th09Data_OpenFiles(directory);
    return Data_Mount();
}

void Th09Data_Unmount(void)
{
    NullHost_CloseFiles();
}
