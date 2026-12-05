#include "th02/assets/loaders/tiles.h"

#include "th02/session.h"

#include <string.h>

RESULT Tiles_LoadSheet(
    READER *const reader, const ALLOCATOR *const allocator, MPN *const out)
{
    *out = (MPN) {};
    uint8_t signature[4];
    Reader_ReadBytes(reader, signature, sizeof(signature));
    const uint16_t count = (uint16_t)Reader_ReadU8(reader) + 1;
    Reader_Skip(reader, 1);
    MUST(Reader_Result(reader));
    FAIL_IF(memcmp(signature, "MPTN", 4) != 0, "Invalid MPN signature");

    const size_t planar_size = (size_t)count * 128;
    FAIL_IF(
        Reader_Remaining(reader) < 48 + planar_size,
        "Truncated MPN palette or tiles");
    MPN tiles = { .count = count };
    for (size_t i = 0; i < 16; i++) {
        const uint8_t red = Reader_ReadU8(reader);
        const uint8_t green = Reader_ReadU8(reader);
        const uint8_t blue = Reader_ReadU8(reader);
        tiles.palette[i] = (GFX_COLOR) { red, green, blue, 255 };
    }
    uint8_t *const planes =
        Reader_ReadAlloc(reader, planar_size, &g_HeapAllocator);
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(planes);
        return result;
    }

    tiles.pixels = Allocator_Alloc(allocator, (size_t)count * 256);
    for (size_t tile = 0; tile < count; tile++) {
        for (size_t y = 0; y < MPN_TILE_HEIGHT; y++) {
            for (size_t x = 0; x < MPN_TILE_WIDTH; x++) {
                uint8_t index = 0;
                const size_t byte = tile * 128 + y * 2 + x / 8;
                for (uint8_t plane = 0; plane < 4; plane++) {
                    index |= ((planes[byte + plane * 32] >> (7 - x % 8)) & 1)
                        << plane;
                }
                tiles.pixels[tile * 256 + y * 16 + x] = index;
            }
        }
    }
    Mem_Free(planes);
    *out = tiles;
    return OK;
}

// Loads a map, skipping its unchecked ten-byte header.
static RESULT M_LoadMap(
    READER *const reader, const ALLOCATOR *const allocator, MAP *const out)
{
    *out = (MAP) {};
    MUST(Reader_Result(reader));
    FAIL_IF(
        Reader_Remaining(reader)
            < 10 + MAP_SECTION_COUNT * MAP_SECTION_ROWS * MAP_COLUMNS,
        "Truncated map data");
    Reader_Skip(reader, 10);
    MAP_SECTION sections[MAP_SECTION_COUNT];
    for (size_t section = 0; section < MAP_SECTION_COUNT; section++) {
        for (size_t row = 0; row < MAP_SECTION_ROWS; row++) {
            Reader_ReadBytes(reader, sections[section].tiles[row], MAP_COLUMNS);
        }
    }
    MUST(Reader_Result(reader));
    MAP_SECTION *const loaded = Allocator_Alloc(allocator, sizeof(sections));
    memcpy(loaded, sections, sizeof(sections));
    out->sections = loaded;
    return OK;
}

static RESULT M_Load(
    VFS *const files, char *const path, BACKGROUND_ASSETS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT map = M_LoadMap(&reader, &out->allocator, &out->map);
    Reader_Close(&reader);
    MUST(map, "%s", path);
    memcpy(path + 7, "mpn", 3);
    MUST(Vfs_Open(files, path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT tiles = Tiles_LoadSheet(&reader, &out->allocator, &out->tiles);
    Reader_Close(&reader);
    return tiles;
}

RESULT Tiles_Load(
    VFS *const files, const uint8_t stage, const ALLOCATOR *const allocator,
    BACKGROUND_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(stage >= STAGE_COUNT, "Invalid stage asset number");
    out->allocator = *allocator;
    char path[] = "stage0.map";
    path[5] += stage;
    const RESULT result = M_Load(files, path, out);
    if (!IS_OK(result)) {
        Tiles_Free(out);
    }
    return result;
}

void Tiles_Free(BACKGROUND_ASSETS *const assets)
{
    Allocator_Free(
        &assets->allocator, (void *)assets->map.sections,
        MAP_SECTION_COUNT * sizeof(MAP_SECTION));
    Allocator_Free(
        &assets->allocator, assets->tiles.pixels,
        (size_t)assets->tiles.count * MPN_TILE_WIDTH * MPN_TILE_HEIGHT);
    memset(assets, 0, sizeof(*assets));
}
