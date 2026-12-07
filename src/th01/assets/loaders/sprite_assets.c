#include "th01/assets/loaders/sprite_assets.h"

#include "core/base/arena.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

#define M_PACKED_SIZE (GRF_WIDTH * GRF_HEIGHT / 8)

RESULT SpriteAssets_LoadPtn(
    READER *const reader, const ALLOCATOR *const allocator, PTN *const out)
{
    *out = (PTN) {};
    uint8_t magic[4];
    Reader_ReadBytes(reader, magic, sizeof(magic));
    Reader_ReadU8(reader);
    const int32_t count = Reader_ReadI8(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(magic, "HPTN", 4) != 0, "Invalid PTN signature");
    FAIL_IF(count < 1 || count > PTN_MAX_IMAGES, "Invalid PTN image count");
    FAIL_IF(
        Reader_Remaining(reader) < 48 + (size_t)count * 513,
        "Truncated PTN sprites");
    PTN sprites = { .count = count };
    for (int32_t i = 0; i < 16; i++) {
        const uint8_t red = Reader_ReadU8(reader);
        const uint8_t green = Reader_ReadU8(reader);
        const uint8_t blue = Reader_ReadU8(reader);
        FAIL_IF(
            red > 15 || green > 15 || blue > 15,
            "Invalid PTN palette component");
        sprites.palette[i] =
            (GFX_COLOR) { red * 17, green * 17, blue * 17, 255 };
    }
    MUST(Reader_Result(reader));
    sprites.pixels = Mem_AllocZ((size_t)count * PTN_WIDTH * PTN_HEIGHT);
    for (int32_t image = 0; image < count; image++) {
        Reader_ReadU8(reader);
        uint8_t *const pixels = sprites.pixels + image * PTN_WIDTH * PTN_HEIGHT;
        for (int32_t plane = 0; plane < 4; plane++) {
            for (int32_t byte = 0; byte < PTN_WIDTH * PTN_HEIGHT / 8; byte++) {
                const uint8_t bits = Reader_ReadU8(reader);
                for (int32_t bit = 0; bit < 8; bit++) {
                    pixels[byte * 8 + bit] |= ((bits >> (7 - bit)) & 1)
                        << plane;
                }
            }
        }
    }
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(sprites.pixels);
        return result;
    }
    const size_t size = (size_t)count * PTN_WIDTH * PTN_HEIGHT;
    uint8_t *const pixels = Allocator_Alloc(allocator, size);
    memcpy(pixels, sprites.pixels, size);
    Mem_Free(sprites.pixels);
    sprites.pixels = pixels;
    *out = sprites;
    return OK;
}

RESULT SpriteAssets_LoadBos(
    READER *const reader, const ALLOCATOR *const allocator, BOS *const out)
{
    *out = (BOS) {};
    uint8_t magic[4];
    Reader_ReadBytes(reader, magic, sizeof(magic));
    const int32_t width_bytes = Reader_ReadU8(reader);
    Reader_Skip(reader, 1);
    const int32_t height = Reader_ReadU8(reader);
    Reader_Skip(reader, 1);
    const int32_t count = Reader_ReadU8(reader);
    Reader_Skip(reader, 7);
    Reader_Skip(reader, 48);
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(magic, "BOSS", 4) != 0, "Invalid BOS signature");
    FAIL_IF(width_bytes == 0 || height == 0, "Invalid BOS dimensions");
    FAIL_IF(count == 0, "Invalid BOS image count");
    const size_t plane_size = (size_t)width_bytes * (size_t)height;
    const size_t packed_size = (size_t)count * plane_size * 5;
    FAIL_IF(packed_size > Reader_Remaining(reader), "Truncated BOS sprites");
    ARENA staging;
    Arena_Create(&staging, "BOS staging", packed_size);
    const uint8_t *const packed =
        Reader_ReadAlloc(reader, packed_size, Arena_Allocator(&staging));
    RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Arena_Free(&staging);
        return result;
    }
    const size_t pixel_count = (size_t)count * plane_size * 8;
    uint8_t *const pixels = Allocator_Alloc(allocator, pixel_count * 2);
    uint8_t *const coverage = pixels + pixel_count;
    for (int32_t image = 0; image < count; image++) {
        const uint8_t *const planes = packed + (size_t)image * plane_size * 5;
        for (size_t byte = 0; byte < plane_size; byte++) {
            for (int32_t bit = 0; bit < 8; bit++) {
                const size_t pixel =
                    ((size_t)image * plane_size + byte) * 8 + bit;
                const uint8_t mask = 0x80 >> bit;
                coverage[pixel] = (planes[byte] & mask) == 0;
                uint8_t color = 0;
                for (int32_t plane = 0; plane < 4; plane++) {
                    if ((planes[(size_t)(plane + 1) * plane_size + byte] & mask)
                        != 0) {
                        color |= 1 << plane;
                    }
                }
                pixels[pixel] = color;
            }
        }
    }
    Arena_Free(&staging);
    *out = (BOS) {
        .width = width_bytes * 8,
        .height = height,
        .count = count,
        .pixels = pixels,
        .coverage = coverage,
    };
    return OK;
}

RESULT SpriteAssets_LoadGrc(
    READER *const reader, const ALLOCATOR *const allocator, GRC *const out)
{
    *out = (GRC) {};
    uint8_t magic[4];
    Reader_ReadBytes(reader, magic, sizeof(magic));
    const int32_t width_bytes = Reader_ReadI16(reader);
    const int32_t height = Reader_ReadI16(reader);
    const int32_t count = Reader_ReadU8(reader);
    Reader_Skip(reader, 7);
    Reader_Skip(reader, 48);
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(magic, "GRCG", 4) != 0, "Invalid GRC signature");
    FAIL_IF(width_bytes < 1 || height < 1, "Invalid GRC dimensions");
    FAIL_IF(count < 1 || count > GRC_MAX_IMAGES, "Invalid GRC image count");
    const size_t packed_size = (size_t)width_bytes * (size_t)height;
    FAIL_IF(packed_size > UINT16_MAX, "GRC image exceeds 16-bit byte count");
    FAIL_IF(
        (size_t)count * packed_size > Reader_Remaining(reader),
        "Truncated GRC sprites");
    const size_t size = (size_t)count * packed_size;
    uint8_t *const packed = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    MUST(Reader_Result(reader));
    GRC sprites = {
        .width = width_bytes * 8,
        .height = height,
        .count = count,
        .coverage = Allocator_Alloc(allocator, size * 8),
    };
    for (size_t i = 0; i < size; i++) {
        const uint8_t bits = packed[i];
        for (int32_t bit = 0; bit < 8; bit++) {
            sprites.coverage[i * 8 + bit] = (bits >> (7 - bit)) & 1;
        }
    }
    Mem_Free(packed);
    *out = sprites;
    return OK;
}

static RESULT M_DecodeRle(
    READER *const reader, const uint8_t run_byte, uint8_t packed[M_PACKED_SIZE])
{
    size_t written = 0;
    while (written < M_PACKED_SIZE) {
        uint8_t value = Reader_ReadU8(reader);
        size_t copies = 1;
        if (value == run_byte) {
            const uint8_t count = Reader_ReadU8(reader);
            if (count != 0) {
                value = Reader_ReadU8(reader);
                copies = (size_t)count + 1;
            }
        }
        MUST(Reader_Result(reader));
        const size_t remaining = M_PACKED_SIZE - written;
        const size_t amount = copies < remaining ? copies : remaining;
        memset(packed + written, value, amount);
        written += amount;
    }
    return OK;
}

RESULT SpriteAssets_LoadGrf(
    READER *const reader, const ALLOCATOR *const allocator, GRF *const out)
{
    *out = (GRF) {};
    uint8_t magic[4];
    Reader_ReadBytes(reader, magic, sizeof(magic));
    Reader_ReadU8(reader);
    const uint8_t run_byte = Reader_ReadU8(reader);
    Reader_ReadU16(reader);
    const uint16_t blue_size = Reader_ReadU16(reader);
    Reader_Skip(reader, 54);
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(magic, "HGRF", 4) != 0, "Invalid GRF signature");
    // Fan translations write spaces (0x2020) as the plane sizes.
    const size_t remaining = Reader_Remaining(reader);
    READER stream =
        Reader_Slice(reader, blue_size < remaining ? blue_size : remaining);
    MUST(Reader_Result(reader));
    uint8_t packed[M_PACKED_SIZE];
    MUST(M_DecodeRle(&stream, run_byte, packed));
    uint8_t *const coverage =
        Allocator_Alloc(allocator, GRF_WIDTH * GRF_HEIGHT);
    for (size_t byte = 0; byte < M_PACKED_SIZE; byte++) {
        for (int32_t bit = 0; bit < 8; bit++) {
            coverage[byte * 8 + bit] = (packed[byte] >> (7 - bit)) & 1;
        }
    }
    *out = (GRF) { .coverage = coverage };
    return OK;
}

static RESULT M_Fill(
    PELLET_ASSETS *const out, const uint8_t *const pellets,
    const size_t pellets_size, const uint8_t *const clouds,
    const size_t clouds_size)
{
    FAIL_IF(pellets_size != 3 * 8, "Invalid pellet.bmp size");
    FAIL_IF(clouds_size != sizeof(out->clouds), "Invalid pellet_c.bmp size");
    for (int32_t image = 0; image < 3; image++) {
        for (int32_t shift = 0; shift < 8; shift++) {
            for (int32_t row = 0; row < 8; row++) {
                const uint16_t value =
                    (uint16_t)((pellets[image * 8 + row] << 8) >> shift);
                out->pellets[image][shift][row][0] = (uint8_t)(value >> 8);
                out->pellets[image][shift][row][1] = (uint8_t)value;
            }
        }
    }
    memcpy(out->clouds, clouds, sizeof(out->clouds));
    return OK;
}

RESULT SpriteAssets_LoadPellets(
    VFS *const files, const ALLOCATOR *const allocator,
    PELLET_ASSETS **const out)
{
    *out = nullptr;
    uint8_t *pellets;
    size_t pellets_size;
    MUST(SpriteSheet_Load(
        files, "pellet.bmp", 8, 8, &g_HeapAllocator, &pellets, &pellets_size));
    uint8_t *clouds = nullptr;
    size_t clouds_size = 0;
    PELLET_ASSETS masks;
    RESULT result = SpriteSheet_Load(
        files, "pellet_c.bmp", 16, 16, &g_HeapAllocator, &clouds, &clouds_size);
    if (IS_OK(result)) {
        result = M_Fill(&masks, pellets, pellets_size, clouds, clouds_size);
    }
    Mem_Free(clouds);
    Mem_Free(pellets);
    MUST(result);
    *out = Allocator_Alloc(allocator, sizeof(masks));
    **out = masks;
    return OK;
}
