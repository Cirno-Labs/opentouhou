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

uint8_t *Th08Data_BuildSht(const TH08_SHT *const sht, size_t *const size)
{
    WRITER out;
    Writer_OpenBuffer(&out, &g_HeapAllocator, nullptr);
    Writer_WriteU16(&out, 0);
    Writer_WriteU16(&out, (uint16_t)sht->table_count);
    Writer_WriteF32(&out, sht->bombs);
    Writer_WriteI32(&out, sht->bomb_window);
    for (int32_t i = 0; i < 11; i++) {
        Writer_WriteF32(&out, sht->floats[i]);
    }
    size_t offset = Writer_Tell(&out) + (size_t)sht->table_count * 8;
    for (int32_t i = 0; i < sht->table_count; i++) {
        Writer_WriteU32(&out, (uint32_t)offset);
        Writer_WriteI32(&out, sht->tables[i].max_power);
        offset += ((size_t)sht->tables[i].count + 1) * 0x38;
    }
    for (int32_t i = 0; i < sht->table_count; i++) {
        const TH08_SHT_TABLE *const table = &sht->tables[i];
        for (int32_t j = 0; j <= table->count; j++) {
            const TH08_SHT_SHOT shot = j < table->count
                ? table->shots[j]
                : (TH08_SHT_SHOT) { .interval = -1 };
            Writer_WriteI16(&out, shot.interval);
            Writer_WriteI16(&out, shot.phase);
            Writer_WriteF32(&out, shot.offset_x);
            Writer_WriteF32(&out, shot.offset_y);
            Writer_WriteF32(&out, shot.size_x);
            Writer_WriteF32(&out, shot.size_y);
            Writer_WriteF32(&out, shot.angle);
            Writer_WriteF32(&out, shot.speed);
            Writer_WriteI16(&out, shot.damage);
            Writer_WriteI16(&out, shot.side);
            Writer_WriteI16(&out, shot.option);
            Writer_WriteI16(&out, shot.kind);
            Writer_WriteI16(&out, shot.script);
            Writer_WriteI16(&out, shot.sound);
            Writer_WriteU32(&out, shot.fire);
            Writer_WriteU32(&out, shot.move);
            Writer_WriteU32(&out, shot.draw);
            Writer_WriteU32(&out, shot.hit);
        }
    }
    uint8_t *const bytes = Writer_TakeBuffer(&out, size);
    Result_Ignore(Writer_Close(&out));
    return bytes;
}
