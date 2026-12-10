#include "th05/assets/loaders/sprite_assets.h"

#include "pc98/zun/bfnt.h"

#include <string.h>

static void M_ConvertPattern(
    uint8_t *const bytes, const uint8_t *const pixels, const size_t count)
{
    uint8_t packets[640] = {};
    const size_t plane_size = count / 8;
    size_t colors = 0;
    size_t offset = 0;
    for (uint8_t color = 1; color < 16; color++) {
        bool present = false;
        for (size_t i = 0; i < count; i++) {
            if (pixels[i] == color) {
                present = true;
                break;
            }
        }
        if (!present) {
            continue;
        }
        if (++colors > 4) {
            return;
        }
        packets[offset++] = 0x80;
        packets[offset++] = color;
        memset(packets + offset, 0, plane_size);
        for (size_t i = 0; i < count; i++) {
            if (pixels[i] == color) {
                packets[offset + i / 8] |= (uint8_t)(0x80u >> (i & 7));
            }
        }
        offset += plane_size;
    }
    packets[offset++] = 0;
    packets[offset++] = 0;
    memcpy(bytes, packets, offset);
}

RESULT SpriteAssets_LoadPatterns(
    READER *const reader, const ALLOCATOR *const allocator,
    const uint16_t tiny_first, const uint16_t tiny_count,
    PATTERN_BANK *const out)
{
    memset(out, 0, sizeof(*out));
    BFNT source = {};
    MUST(Bfnt_Load(reader, &g_HeapAllocator, &source));
    const bool valid = source.bits_per_pixel == 4
        && (uint32_t)tiny_first + tiny_count <= (uint32_t)source.count
        && (tiny_count == 0
            || (source.width == source.height
                && (source.width == 16 || source.width == 32)));
    if (!valid) {
        Mem_Free((void *)source.pixels);
        return FAIL("Invalid packed pattern mode or conversion range");
    }
    const size_t count = (size_t)source.width * source.height;
    const size_t stride = count / 8 * 5;
    uint8_t *const bytes = Allocator_AllocZ(allocator, stride * source.count);
    for (size_t image = 0; image < (size_t)source.count; image++) {
        uint8_t *const target = bytes + image * stride;
        const uint8_t *const pixels = source.pixels + image * count;
        for (size_t i = 0; i < count; i++) {
            const uint8_t pixel = pixels[i];
            const uint8_t bit = (uint8_t)(0x80u >> (i & 7));
            if (pixel != 0) {
                target[i / 8] |= bit;
            }
            for (size_t plane = 0; plane < 4; plane++) {
                if ((pixel & (1u << plane)) != 0) {
                    target[(plane + 1) * (count / 8) + i / 8] |= bit;
                }
            }
        }
        if (image >= tiny_first && image < (uint32_t)tiny_first + tiny_count) {
            M_ConvertPattern(target, pixels, count);
        }
    }
    Mem_Free((void *)source.pixels);
    *out = (PATTERN_BANK) {
        .width = source.width,
        .height = source.height,
        .count = source.count,
        .bytes = bytes,
        .has_palette = source.has_palette,
    };
    memcpy(out->palette, source.palette, sizeof(out->palette));
    return OK;
}

RESULT SpriteAssets_LoadTiles(
    READER *const reader, const ALLOCATOR *const allocator,
    TILE_IMAGES *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t magic[4] = {};
    Reader_ReadBytes(reader, magic, sizeof(magic));
    const uint16_t last = Reader_ReadU16(reader);
    TILE_IMAGES tiles = {};
    for (size_t i = 0; i < 16; i++) {
        const uint8_t red = Reader_ReadU8(reader);
        const uint8_t green = Reader_ReadU8(reader);
        const uint8_t blue = Reader_ReadU8(reader);
        tiles.palette[i] = (GFX_COLOR) {
            (red >> 4) * 17,
            (green >> 4) * 17,
            (blue >> 4) * 17,
            255,
        };
    }
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(magic, "MPTN", 4) != 0, "Invalid MPN header");
    FAIL_IF(last > 510, "MPN tiles exceed one 64 KiB segment");
    tiles.count = last + 1;
    const size_t size = (size_t)tiles.count * 128;
    FAIL_IF(Reader_Remaining(reader) < size, "Truncated MPN tiles");
    uint8_t *const storage = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(storage);
        return result;
    }
    uint8_t *const pixels =
        Allocator_AllocZ(allocator, (size_t)tiles.count * 256);
    for (size_t tile = 0; tile < tiles.count; tile++) {
        for (size_t y = 0; y < 16; y++) {
            for (size_t x = 0; x < 16; x++) {
                for (size_t plane = 0; plane < 4; plane++) {
                    if ((storage[tile * 128 + plane * 32 + y * 2 + x / 8]
                         & (0x80u >> (x & 7)))
                        != 0) {
                        pixels[tile * 256 + y * 16 + x] |=
                            (uint8_t)(1u << plane);
                    }
                }
            }
        }
    }
    Mem_Free(storage);
    tiles.pixels = pixels;
    *out = tiles;
    return OK;
}

RESULT SpriteAssets_LoadMasks(READER *const reader, TRANSITION_MASKS *const out)
{
    FAIL_IF(
        Reader_Remaining(reader) != sizeof(out->bytes),
        "Transition masks require 2048 bytes");
    TRANSITION_MASKS masks = {};
    Reader_ReadBytes(reader, masks.bytes, sizeof(masks.bytes));
    MUST(Reader_Result(reader));
    *out = masks;
    return OK;
}
