#include "th02/assets/loaders/gameplay.h"

#include "core/base/utils.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

static const struct {
    const char *path;
    int32_t width;
    int32_t height;
    int32_t count;
} m_PlayerSheets[] = {
    { "miko.bft", 32, 48, 10 },
    { "miko32.bft", 32, 32, 38 },
    { "miko16.bft", 16, 16, 80 },
};

static RESULT M_LoadBullets(VFS *const files, BULLET_IMAGES *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *pellet;
    size_t pellet_size;
    MUST(SpriteSheet_Load(
        files, "pellet.bmp", 8, 8, &g_HeapAllocator, &pellet, &pellet_size));
    RESULT result = OK;
    if (pellet_size != 8) {
        result = FAIL("Invalid pellet.bmp size");
    } else {
        for (size_t shift = 0; shift < 8; shift++) {
            for (size_t row = 0; row < 8; row++) {
                const unsigned wide = pellet[row];
                out->rows[shift][row] =
                    (uint16_t)((wide >> shift) | (wide << (16 - shift)));
            }
        }
    }
    Mem_Free(pellet);
    return result;
}

static RESULT M_LoadSparks(VFS *const files, SPARK_IMAGES *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *sparks;
    size_t sparks_size;
    MUST(SpriteSheet_Load(
        files, "sparks.bmp", 8, 8, &g_HeapAllocator, &sparks, &sparks_size));
    RESULT result = OK;
    if (sparks_size != 8 * 8) {
        result = FAIL("Invalid sparks.bmp size");
    } else {
        for (size_t shift = 0; shift < 8; shift++) {
            for (size_t image = 0; image < 8; image++) {
                for (size_t row = 0; row < 8; row++) {
                    const unsigned wide = sparks[image * 8 + row];
                    out->rows[shift][image][row] =
                        (uint16_t)((wide >> shift) | (wide << (16 - shift)));
                }
            }
        }
    }
    Mem_Free(sparks);
    return result;
}

static RESULT M_LoadPointNumbers(VFS *const files, POINT_NUMBER_FONT *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *glyphs;
    size_t glyphs_size;
    MUST(SpriteSheet_Load(
        files, "pointnum.bmp", 8, 8, &g_HeapAllocator, &glyphs, &glyphs_size));
    RESULT result = OK;
    if (glyphs_size != sizeof(out->rows)) {
        result = FAIL("Invalid pointnum.bmp size");
    } else {
        memcpy(out->rows, glyphs, sizeof(out->rows));
    }
    Mem_Free(glyphs);
    return result;
}

static RESULT M_RegisterSheet(
    GAMEPLAY_ASSETS *const assets, const BFNT *const sprites,
    const int32_t width, const int32_t height, const int32_t count)
{
    FAIL_IF(
        sprites->width != width || sprites->height != height
            || sprites->count != count || sprites->bits_per_pixel != 4,
        "Invalid gameplay sprite sheet dimensions");
    MUST(SpriteAssets_AppendPatterns(&assets->patterns, sprites));
    if (sprites->has_palette) {
        memcpy(
            assets->sprite_palette, sprites->palette,
            sizeof(assets->sprite_palette));
        assets->has_sprite_palette = true;
    }
    return OK;
}

static RESULT M_LoadShared(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    Patterns_Init(&out->patterns, allocator);
    MUST(M_LoadPointNumbers(files, &out->numbers));
    MUST(M_LoadSparks(files, &out->sparks));
    MUST(M_LoadBullets(files, &out->bullets));
    MUST(Scripts_LoadBonusLabels(font, allocator, &out->bonus));
    MUST(Scripts_LoadDialogueScripts(font, &out->bosses.scripts));
    MUST(Scripts_LoadPauseLabels(font, allocator, &out->pause));
    MUST(Scripts_LoadStageTitles(font, allocator, &out->titles));
    MUST(Pictures_LoadBackdrop(files, allocator, &out->backdrop));
    for (size_t i = 0; i < ARRAY_SIZE(m_PlayerSheets); i++) {
        BFNT sprites;
        MUST(
            SpriteAssets_LoadBfnt(
                files, m_PlayerSheets[i].path, VFS_IN_MEMORY, &g_HeapAllocator,
                &sprites),
            "%s", m_PlayerSheets[i].path);
        const RESULT result = M_RegisterSheet(
            out, &sprites, m_PlayerSheets[i].width, m_PlayerSheets[i].height,
            m_PlayerSheets[i].count);
        Mem_Free((void *)sprites.pixels);
        MUST(result, "%s", m_PlayerSheets[i].path);
    }
    for (uint16_t slot = 48; slot < 128; slot++) {
        MUST(Patterns_ConvertTiny(&out->patterns, slot));
    }
    return SpriteAssets_LoadGaiji(files, VFS_IN_MEMORY, out->gaiji);
}

RESULT GameplayAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_LoadShared(files, font, allocator, out));
    for (uint8_t shot = 0; shot < SHOT_TYPE_COUNT; shot++) {
        MUST(SpriteAssets_LoadBomb(files, shot, allocator, &out->bombs[shot]));
    }
    MUST(SpriteAssets_LoadMarisa(files, allocator, &out->bosses.marisa));
    MUST(SpriteAssets_LoadMima(files, allocator, &out->bosses.mima));
    MUST(SpriteAssets_LoadSigma(files, allocator, &out->bosses.sigma));
    for (uint8_t stage = 0; stage < STAGE_COUNT; stage++) {
        out->stage_patterns[stage] = out->patterns;
        MUST(SpriteAssets_LoadStage(
            files, stage, allocator, &out->stage_patterns[stage],
            &out->stages[stage]));
        MUST(Scripts_LoadDialogue(
            files, stage, font, allocator, &out->bosses.stages[stage]));
    }
    return OK;
}
