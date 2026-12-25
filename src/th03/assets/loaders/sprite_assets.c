#include "th03/assets/loaders/sprite_assets.h"

#include "pc98/translator/cdg.h"

#include <string.h>

static RESULT M_Decode(
    READER *const reader, const ALLOCATOR *const allocator,
    const uint16_t plane_size, const bool grouped_mask, SPRITE_BANK *const bank)
{
    const size_t size = (size_t)plane_size * 5 * bank->count;
    uint8_t *const storage = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(storage);
        return result;
    }
    const size_t image_size = (size_t)bank->width * bank->height;
    SPRITE_PIXEL *const pixels =
        Allocator_Alloc(allocator, image_size * bank->count * sizeof(*pixels));
    for (size_t image = 0; image < bank->count; image++) {
        const uint8_t *const planes = storage + image * 5 * plane_size;
        for (size_t y = 0; y < bank->height; y++) {
            for (size_t x = 0; x < bank->width; x++) {
                const size_t at =
                    (bank->height - 1 - y) * (bank->width / 8) + x / 8;
                const uint8_t bit = (uint8_t)(0x80u >> (x & 7));
                SPRITE_PIXEL *const pixel =
                    &pixels[image * image_size + y * bank->width + x];
                pixel->color = 0;
                pixel->clear = (planes[at] & bit) != 0;
                pixel->active = true;
                if (grouped_mask) {
                    const size_t group = at & ~(size_t)3;
                    const int32_t bits = planes[group] | planes[group + 1]
                        | planes[group + 2] | planes[group + 3];
                    pixel->active = bits != 0;
                }
                for (size_t plane = 0; plane < 4; plane++) {
                    if ((planes[(plane + 1) * plane_size + at] & bit) != 0) {
                        pixel->color |= (uint8_t)(1u << plane);
                    }
                }
            }
        }
    }
    Mem_Free(storage);
    bank->pixels = pixels;
    return OK;
}

RESULT SpriteAssets_LoadCdg(
    READER *const reader, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    memset(out, 0, sizeof(*out));
    SPRITE_BANK bank = {};
    const uint16_t plane_size = Reader_ReadU16(reader);
    bank.width = Reader_ReadU16(reader);
    bank.height = Reader_ReadU16(reader);
    Reader_Skip(reader, 4);
    bank.count = Reader_ReadU8(reader);
    const uint8_t flags = Reader_ReadU8(reader);
    const uint16_t reserved1 = Reader_ReadU16(reader);
    const uint16_t reserved2 = Reader_ReadU16(reader);
    MUST(Reader_Result(reader));
    if (bank.count == 0) {
        bank.count = 1;
    }
    FAIL_IF(
        bank.width == 0 || bank.width % 32 != 0 || bank.height == 0
            || plane_size != (uint32_t)(bank.width / 8) * bank.height
            || flags != 0 || reserved1 != 0 || reserved2 != 0,
        "Unsupported TH03 CDG geometry");
    const size_t size = (size_t)plane_size * 5 * bank.count;
    FAIL_IF(Reader_Remaining(reader) != size, "CDG plane extent differs");
    MUST(M_Decode(reader, allocator, plane_size, false, &bank));
    *out = bank;
    return OK;
}

RESULT SpriteAssets_LoadMrs(
    READER *const reader, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        Reader_Remaining(reader) != 33120,
        "MRS requires five 288 by 184 planes");
    SPRITE_BANK bank = {
        .width = 288,
        .height = 184,
        .count = 1,
    };
    MUST(M_Decode(reader, allocator, 6624, true, &bank));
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
    pixel->clear = color != TRANSLATOR_CDG_CLEAR;
    pixel->color = color == TRANSLATOR_CDG_CLEAR ? 0 : (uint8_t)color;
}

void SpriteAssets_PasteCdg(
    const char *const path, SPRITE_BANK *const bank,
    const GFX_COLOR palette[16])
{
    const CDG_SHEET sheet = {
        .width = bank->width,
        .height = bank->height,
        .count = bank->count,
        .transparent = true,
        .palette = palette,
        .put = M_Put,
        .context = bank,
    };
    TranslatorCdg_Edits(path, &sheet);
}

void SpriteAssets_Free(
    SPRITE_BANK *const bank, const ALLOCATOR *const allocator)
{
    if (bank->pixels != nullptr) {
        Allocator_Free(
            allocator, (void *)bank->pixels,
            (size_t)bank->width * bank->height * bank->count
                * sizeof(*bank->pixels));
    }
    memset(bank, 0, sizeof(*bank));
}

RESULT SpriteAssets_GetPixel(
    const SPRITE_BANK *const bank, const uint16_t image, const int32_t x,
    const int32_t y, SPRITE_PIXEL *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        image >= bank->count || x < 0 || x >= bank->width || y < 0
            || y >= bank->height || bank->pixels == nullptr,
        "Sprite pixel outside bank");
    *out = bank->pixels[((size_t)image * bank->height + y) * bank->width + x];
    return OK;
}
