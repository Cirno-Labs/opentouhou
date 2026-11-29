#include "th03/assets/sprites.h"

#include <string.h>

RESULT Sprites_LoadCdg(
    READER *const reader, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    memset(out, 0, sizeof(*out));
    SPRITE_BANK bank = {};
    bank.plane_size = Reader_ReadU16(reader);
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
            || bank.plane_size != (uint32_t)(bank.width / 8) * bank.height
            || flags != 0 || reserved1 != 0 || reserved2 != 0,
        "Unsupported TH03 CDG geometry");
    const size_t size = (size_t)bank.plane_size * 5 * bank.count;
    FAIL_IF(Reader_Remaining(reader) != size, "CDG plane extent differs");
    bank.planes = Reader_ReadAlloc(reader, size, allocator);
    MUST(Reader_Result(reader));
    *out = bank;
    return OK;
}

RESULT Sprites_LoadMrs(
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
        .plane_size = 6624,
        .grouped_mask = true,
    };
    bank.planes = Reader_ReadAlloc(reader, 33120, allocator);
    MUST(Reader_Result(reader));
    *out = bank;
    return OK;
}

void Sprites_Free(SPRITE_BANK *const bank, const ALLOCATOR *const allocator)
{
    if (bank->planes != nullptr) {
        Allocator_Free(
            allocator, (void *)bank->planes,
            (size_t)bank->plane_size * 5 * bank->count);
    }
    memset(bank, 0, sizeof(*bank));
}

RESULT Sprites_Pixel(
    const SPRITE_BANK *const bank, const uint16_t image, const int32_t x,
    const int32_t y, SPRITE_PIXEL *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        image >= bank->count || x < 0 || x >= bank->width || y < 0
            || y >= bank->height || bank->planes == nullptr,
        "Sprite pixel outside bank");
    const size_t at =
        (size_t)(bank->height - 1 - y) * (bank->width / 8) + (size_t)x / 8;
    const uint8_t bit = (uint8_t)(0x80u >> (x & 7));
    const uint8_t *const planes =
        bank->planes + (size_t)image * 5 * bank->plane_size;
    out->clear = (planes[at] & bit) != 0;
    out->active = true;
    if (bank->grouped_mask) {
        const size_t group = at & ~(size_t)3;
        out->active = (planes[group] | planes[group + 1] | planes[group + 2]
                       | planes[group + 3])
            != 0;
    }
    for (size_t plane = 0; plane < 4; plane++) {
        if ((planes[(plane + 1) * bank->plane_size + at] & bit) != 0) {
            out->color |= (uint8_t)(1u << plane);
        }
    }
    return OK;
}
