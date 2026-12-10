#include "th05/assets/loaders/sprite_assets.h"

#include <string.h>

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
