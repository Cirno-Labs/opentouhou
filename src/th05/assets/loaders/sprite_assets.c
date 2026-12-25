#include "th05/assets/loaders/sprite_assets.h"

#include "pc98/translator/cdg.h"

#include <string.h>

RESULT SpriteAssets_LoadCdg(
    READER *const reader, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    memset(out, 0, sizeof(*out));
    const uint16_t plane_size = Reader_ReadU16(reader);
    SPRITE_BANK bank = {};
    bank.width = Reader_ReadU16(reader);
    bank.height = Reader_ReadU16(reader);
    Reader_Skip(reader, 2);
    const uint16_t row_dwords = Reader_ReadU16(reader);
    bank.count = Reader_ReadU8(reader);
    const uint8_t layout = Reader_ReadU8(reader);
    Reader_Skip(reader, 4);
    MUST(Reader_Result(reader));
    FAIL_IF(
        bank.width == 0 || bank.height == 0 || bank.count == 0
            || (uint32_t)row_dwords * 4 != ((uint32_t)bank.width + 7) / 8
            || (uint64_t)row_dwords * 4 * bank.height != plane_size
            || layout > CDG_ALPHA,
        "Invalid CDG geometry or layout");
    bank.layout = (CDG_LAYOUT)layout;
    const size_t planes = layout == CDG_COLORS //
        ? 4
        : layout == CDG_ALPHA //
            ? 1
            : 5;
    const size_t size = (size_t)plane_size * planes * bank.count;
    FAIL_IF(Reader_Remaining(reader) != size, "CDG plane extent differs");
    uint8_t *const storage = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(storage);
        return result;
    }
    const size_t count = (size_t)bank.width * bank.height * bank.count;
    SPRITE_PIXEL *const pixels =
        Allocator_Alloc(allocator, count * sizeof(*pixels));
    for (size_t image = 0; image < bank.count; image++) {
        const uint8_t *const source = storage + image * planes * plane_size;
        for (size_t y = 0; y < bank.height; y++) {
            for (size_t x = 0; x < bank.width; x++) {
                const size_t at =
                    (bank.height - 1 - y) * row_dwords * 4 + x / 8;
                const uint8_t bit = (uint8_t)(0x80u >> (x & 7));
                SPRITE_PIXEL *const pixel =
                    &pixels[(image * bank.height + y) * bank.width + x];
                pixel->color = 0;
                pixel->mask = layout == CDG_COLORS || (source[at] & bit) != 0;
                if (layout != CDG_ALPHA) {
                    const size_t first = layout == CDG_COLORS ? 0 : 1;
                    for (size_t plane = 0; plane < 4; plane++) {
                        if ((source[(first + plane) * plane_size + at] & bit)
                            != 0) {
                            pixel->color |= (uint8_t)(1u << plane);
                        }
                    }
                }
            }
        }
    }
    Mem_Free(storage);
    bank.pixels = pixels;
    *out = bank;
    return OK;
}

static void M_Put(
    void *const context, const int32_t image, const int32_t x, const int32_t y,
    const int32_t color)
{
    const SPRITE_BANK *const bank = context;
    // Only loaders paste, before the users of the bank see its pixels.
    SPRITE_PIXEL *const pixel =
        (SPRITE_PIXEL *)&bank->pixels
            [((size_t)image * bank->height + (size_t)y) * bank->width
             + (size_t)x];
    pixel->mask = color != TRANSLATOR_CDG_CLEAR;
    pixel->color = color == TRANSLATOR_CDG_CLEAR || bank->layout == CDG_ALPHA
        ? 0
        : (uint8_t)color;
}

void SpriteAssets_PasteCdg(
    const char *const path, SPRITE_BANK *const bank,
    const GFX_COLOR palette[16])
{
    const CDG_SHEET sheet = {
        .width = bank->width,
        .height = bank->height,
        .count = bank->count,
        .transparent = bank->layout != CDG_COLORS,
        .palette = palette,
        .put = M_Put,
        .context = bank,
    };
    TranslatorCdg_Edits(path, &sheet);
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
