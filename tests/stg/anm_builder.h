#pragma once

// Builds ANM entries with embedded pictures for image-overlay tests.

#include "core/base/memory.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ANM_BUILDER_HEADER_SIZE 64
#define ANM_BUILDER_SPRITE_SIZE 20
#define ANM_BUILDER_IMAGE_HEADER_SIZE 16
#define ANM_BUILDER_NEXT_OFFSET 56

typedef struct {
    float x;
    float y;
    float width;
    float height;
} ANM_BUILDER_SPRITE;

// Describes one entry: its sprites, the name of its image, and the image
// that it embeds, pixels_size bytes of width x height pixels of format.
// An entry with pixels of nullptr embeds none.
typedef struct {
    const ANM_BUILDER_SPRITE *sprites;
    int32_t sprite_count;
    const char *name;
    uint16_t format;
    uint16_t width;
    uint16_t height;
    const uint8_t *pixels;
    size_t pixels_size;
} ANM_BUILDER_ENTRY;

// Returns where the pixels of entry's image are in the entry.
[[maybe_unused]] static size_t AnmBuilder_GetPixelsOffset(
    const ANM_BUILDER_ENTRY *const entry)
{
    return ANM_BUILDER_HEADER_SIZE
        + (size_t)entry->sprite_count * (4 + ANM_BUILDER_SPRITE_SIZE)
        + strlen(entry->name) + 1 + ANM_BUILDER_IMAGE_HEADER_SIZE;
}

// Returns an ANM file of count entries, *size bytes that Mem_Free
// releases.
[[maybe_unused]] static uint8_t *AnmBuilder_BuildVersion(
    const ANM_BUILDER_ENTRY *const entries, const int32_t count,
    const int32_t version, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    for (int32_t i = 0; i < count; i++) {
        const ANM_BUILDER_ENTRY *const entry = &entries[i];
        const size_t sprites_at =
            ANM_BUILDER_HEADER_SIZE + (size_t)entry->sprite_count * 4;
        const size_t name_at =
            sprites_at + (size_t)entry->sprite_count * ANM_BUILDER_SPRITE_SIZE;
        const size_t image_at = name_at + strlen(entry->name) + 1;
        const bool embeds = entry->pixels != nullptr;
        const size_t entry_size = embeds
            ? image_at + ANM_BUILDER_IMAGE_HEADER_SIZE + entry->pixels_size
            : image_at;
        if (version == 7) {
            Writer_WriteU32(&writer, 7);
            Writer_WriteU16(&writer, (uint16_t)entry->sprite_count);
            Writer_WriteU16(&writer, 0);
            Writer_WriteU16(&writer, 0);
            Writer_WriteU16(&writer, entry->width);
            Writer_WriteU16(&writer, entry->height);
            Writer_WriteU16(&writer, entry->format);
            Writer_WriteU32(&writer, (uint32_t)name_at);
            Writer_WriteU32(&writer, 0);
            Writer_WriteU32(&writer, 0);
            Writer_WriteU32(&writer, embeds ? (uint32_t)image_at : 0);
            Writer_WriteU32(&writer, embeds ? 1 : 0);
            Writer_WriteU32(&writer, i + 1 < count ? (uint32_t)entry_size : 0);
            for (int32_t word = 0; word < 6; word++) {
                Writer_WriteU32(&writer, 0);
            }
        } else {
            Writer_WriteU32(&writer, (uint32_t)entry->sprite_count);
            Writer_WriteU32(&writer, 0); // scripts
            Writer_WriteU32(&writer, 0);
            Writer_WriteU32(&writer, entry->width);
            Writer_WriteU32(&writer, entry->height);
            Writer_WriteU32(&writer, entry->format);
            Writer_WriteU32(&writer, 0); // color key
            Writer_WriteU32(&writer, (uint32_t)name_at);
            Writer_WriteU32(&writer, 0);
            Writer_WriteU32(&writer, 0);
            Writer_WriteU32(&writer, 2); // version
            Writer_WriteU32(&writer, 0);
            Writer_WriteU32(&writer, embeds ? (uint32_t)image_at : 0);
            Writer_WriteU32(&writer, embeds ? 1 : 0);
            Writer_WriteU32(&writer, i + 1 < count ? (uint32_t)entry_size : 0);
            Writer_WriteU32(&writer, 0);
        }
        for (int32_t j = 0; j < entry->sprite_count; j++) {
            Writer_WriteU32(
                &writer,
                (uint32_t)(sprites_at + (size_t)j * ANM_BUILDER_SPRITE_SIZE));
        }
        for (int32_t j = 0; j < entry->sprite_count; j++) {
            Writer_WriteU32(&writer, (uint32_t)j);
            Writer_WriteF32(&writer, entry->sprites[j].x);
            Writer_WriteF32(&writer, entry->sprites[j].y);
            Writer_WriteF32(&writer, entry->sprites[j].width);
            Writer_WriteF32(&writer, entry->sprites[j].height);
        }
        Writer_WriteBytes(&writer, entry->name, strlen(entry->name) + 1);
        if (embeds) {
            Writer_WriteBytes(&writer, "THTX", 4);
            Writer_WriteU16(&writer, 0);
            Writer_WriteU16(&writer, entry->format);
            Writer_WriteU16(&writer, entry->width);
            Writer_WriteU16(&writer, entry->height);
            Writer_WriteU32(&writer, (uint32_t)entry->pixels_size);
            Writer_WriteBytes(&writer, entry->pixels, entry->pixels_size);
        }
    }
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

// Returns a version-2 ANM file of count entries.
[[maybe_unused]] static uint8_t *AnmBuilder_Build(
    const ANM_BUILDER_ENTRY *const entries, const int32_t count,
    size_t *const size)
{
    return AnmBuilder_BuildVersion(entries, count, 2, size);
}
