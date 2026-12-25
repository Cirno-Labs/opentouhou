#include "th05/assets/loaders/gameplay.h"

#include "core/base/utils.h"
#include "pc98/zun/palette.h"

#include <string.h>

// Loads MAIN's pattern banks, eye catch, stage data and the assets of the
// gameplay owners.

static const char *const m_HeroPaths[CHARACTER_COUNT] = {
    "main/REIMU.BFT",
    "main/MARI.BFT",
    "main/MIMA.BFT",
    "main/YUKA.BFT",
};

static const char *const m_ShotPaths[CHARACTER_COUNT] = {
    "main/REIMU16.BFT",
    "main/MARI16.BFT",
    "main/MIMA16.BFT",
    "main/YUKA16.BFT",
};

static const char *const m_BombPaths[2] = {
    "main/BOMB0.BFT",
    "main/BOMB3.BFT",
};

// Stage 6 reuses Stage 5's patterns and draws no tiles.
static const char *const m_StagePatternPaths[STAGE_EXTRA + 1] = {
    "main/ST00.BFT", "main/ST01.BFT", "main/ST02.BFT", "main/ST03.BFT",
    "main/ST04.BFT", "main/ST04.BFT", "main/ST06.BFT",
};

static const char *const m_TilePaths[STAGE_EXTRA + 1] = {
    "main/ST00.MPN", "main/ST01.MPN", "main/ST02.MPN", "main/ST03.MPN",
    "main/ST04.MPN", nullptr,         "main/ST06.MPN",
};

static const char *const m_MapPaths[STAGE_EXTRA + 1] = {
    "main/ST00.MAP", "main/ST01.MAP", "main/ST02.MAP", "main/ST03.MAP",
    "main/ST04.MAP", "main/ST05.MAP", "main/ST06.MAP",
};

static const char *const m_ScriptPaths[STAGE_EXTRA + 1] = {
    "main/ST00.STD", "main/ST01.STD", "main/ST02.STD", "main/ST03.STD",
    "main/ST04.STD", "main/ST05.STD", "main/ST06.STD",
};

// The demos in their order; DEMO5.REC is the second half of the Extra
// demo, which the pre-boss dialogue reads.
static const char *const m_DemoPaths[SESSION_DEMO_COUNT] = {
    "main/DEMO0.REC", "main/DEMO1.REC", "main/DEMO2.REC",
    "main/DEMO3.REC", "main/DEMO4.REC",
};

static RESULT M_LoadPatterns(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const uint16_t tiny_first, const uint16_t tiny_count,
    BFNT_PATTERN_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result =
        Bfnt_LoadPatterns(&reader, allocator, tiny_first, tiny_count, out);
    Reader_Close(&reader);
    return result;
}

// Joins two 16 by 16 banks into one, as consecutive global patterns.
static RESULT M_JoinSmall(
    const BFNT_PATTERN_BANK *const first, const BFNT_PATTERN_BANK *const second,
    const ALLOCATOR *const allocator, BFNT_PATTERN_BANK *const out)
{
    FAIL_IF(
        first->width != 16 || first->height != 16 || second->width != 16
            || second->height != 16,
        "Invalid MAIN 16 by 16 bank");
    const size_t stride = 16 * 16 / 8 * 5;
    const size_t first_size = stride * first->count;
    uint8_t *const bytes =
        Allocator_Alloc(allocator, first_size + stride * second->count);
    memcpy(bytes, first->bytes, first_size);
    memcpy(bytes + first_size, second->bytes, stride * second->count);
    *out = *first;
    out->count = (uint16_t)(first->count + second->count);
    out->bytes = bytes;
    return OK;
}

static RESULT M_LoadStage(
    VFS *const files, const STAGE stage, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_STAGE_ASSETS *const out)
{
    MUST(M_LoadPatterns(
        files, m_StagePatternPaths[stage], allocator, 0, 0, &out->patterns));
    READER reader;
    RESULT result = OK;
    if (m_TilePaths[stage] != nullptr) {
        MUST(Vfs_Open(files, m_TilePaths[stage], VFS_STREAM, &reader));
        result = SpriteAssets_LoadTiles(&reader, allocator, &out->tiles);
        Reader_Close(&reader);
        MUST(result);
    }
    MUST(Vfs_Open(files, m_MapPaths[stage], VFS_STREAM, &reader));
    result = Scripts_LoadMap(&reader, allocator, &out->map);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, m_ScriptPaths[stage], VFS_STREAM, &reader));
    result = Scripts_LoadStage(&reader, allocator, &out->script);
    Reader_Close(&reader);
    MUST(result);
    MUST(Scripts_ValidateStage(&out->script, &out->map));
    MUST(Boss_Load(files, stage, allocator, &out->boss));
    return Transition_LoadTitles(&out->script, font, allocator, &out->titles);
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, FONT_ASSETS_GAIJI_FILE, VFS_STREAM, &reader));
    RESULT result = FontAssets_LoadGaiji(&reader, out->gaiji);
    Reader_Close(&reader);
    MUST(result);
    MUST(Palette_LoadFile(files, "main/EYE.RGB", out->eye_palette));
    MUST(Vfs_Open(files, "main/EYE.CDG", VFS_STREAM, &reader));
    result = SpriteAssets_LoadCdg(&reader, allocator, &out->eye);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->eye.width != 288 || out->eye.height != 130 || out->eye.count != 1
            || out->eye.layout != CDG_COLORS,
        "Invalid MAIN eye geometry or layout");
    SpriteAssets_PasteCdg("main/EYE.CDG", &out->eye, out->eye_palette);
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        BFNT_PATTERN_BANK *const hero = &out->heroes[character];
        MUST(M_LoadPatterns(
            files, m_HeroPaths[character], allocator, 0, 0, hero));
        FAIL_IF(
            hero->width != 32 || hero->height != 48 || hero->count != 3,
            "Invalid MAIN hero bank");
    }
    MUST(M_LoadPatterns(files, "main/MIKOD.BFT", allocator, 0, 0, &out->death));
    MUST(M_LoadPatterns(
        files, "main/MIKO32.BFT", allocator, 8, 8, &out->large_patterns));
    FAIL_IF(
        out->death.width != 48 || out->death.height != 48
            || out->death.count != 1 || out->large_patterns.width != 32
            || out->large_patterns.height != 32
            || out->large_patterns.count != 16,
        "Invalid MAIN shared pattern banks");
    BFNT_PATTERN_BANK shared;
    MUST(M_LoadPatterns(files, "main/MIKO16.BFT", allocator, 0, 136, &shared));
    FAIL_IF(shared.count != 143, "Invalid MAIN 16 by 16 bank");
    MUST(M_LoadPatterns(
        files, "main/ST06_16.BFT", allocator, 0, 136, &out->extra_patterns));
    FAIL_IF(
        out->extra_patterns.width != 16 || out->extra_patterns.height != 16
            || out->extra_patterns.count != 143,
        "Invalid MAIN Extra 16 by 16 bank");
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        BFNT_PATTERN_BANK shots;
        MUST(M_LoadPatterns(
            files, m_ShotPaths[character], allocator, 0, 16, &shots));
        FAIL_IF(shots.count != 16, "Invalid MAIN shot bank");
        MUST(M_JoinSmall(
            &shots, &shared, allocator, &out->small_patterns[character]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_BombPaths); i++) {
        MUST(M_LoadPatterns(
            files, m_BombPaths[i], allocator, 0, 0, &out->bomb_patterns[i]));
    }
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        const BFNT_PATTERN_BANK *const bomb =
            &out->bomb_patterns[character == CHARACTER_YUUKA];
        MUST(Bomb_Load(
            files, character, bomb, GAMEPLAY_BOMB_FIRST, allocator,
            &out->bombs[character]));
    }
    MUST(CurveBullets_Load(files, &out->curve_bullets));
    MUST(Hud_Load(font, allocator, &out->hud));
    MUST(Transition_Load(files, font, allocator, &out->transition));
    MUST(StageBonus_Load(font, allocator, &out->bonus));
    for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
        MUST(M_LoadStage(files, stage, font, allocator, &out->stages[stage]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(out->demos); i++) {
        MUST(Vfs_Open(files, m_DemoPaths[i], VFS_STREAM, &reader));
        result = Scripts_LoadDemo(&reader, allocator, &out->demos[i]);
        Reader_Close(&reader);
        MUST(result);
    }
    MUST(Vfs_Open(files, "main/DEMO5.REC", VFS_STREAM, &reader));
    result = Scripts_LoadDemo(&reader, allocator, &out->extra_demo_end);
    Reader_Close(&reader);
    MUST(result);
    return OK;
}

RESULT GameplayAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_Load(files, font, allocator, out));
    out->font = font;
    return OK;
}
