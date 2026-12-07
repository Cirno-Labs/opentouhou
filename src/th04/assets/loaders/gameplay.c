#include "th04/assets/loaders/gameplay.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/bullets.h"
#include "th04/display/draw.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/effects.h"
#include "th04/enemies.h"
#include "th04/high_scores.h"
#include "th04/items.h"
#include "th04/lasers.h"
#include "th04/midboss.h"
#include "th04/performance.h"
#include "th04/player.h"
#include "th04/point_numbers.h"
#include "th04/scene.h"
#include "th04/score.h"
#include "th04/shots.h"
#include "th04/sparks.h"
#include "th04/stage.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

static const char *const m_HeroPaths[] = {
    "main/MIKO.BFT",
    "main/MARI.BFT",
};

static const char *const m_EyePaths[] = {
    "main/EYE0.CDG", "main/EYE1.CDG", "main/EYE2.CDG",
    "main/EYE3.CDG", "main/EYE4.CDG",
};

static const char *const m_DemoPaths[] = {
    "main/DEMO1.REC",
    "main/DEMO2.REC",
    "main/DEMO3.REC",
    "main/DEMO4.REC",
};

static const char *const m_StagePatternPaths[] = {
    "main/ST00.BFT", "main/ST01.BFT", "main/ST02.BFT", "main/ST03.BFT",
    "main/ST04.BFT", "main/ST05.BFT", "main/ST06.BFT",
};

static const char *const m_TilePaths[] = {
    "main/ST00.MPN", "main/ST01.MPN", "main/ST02.MPN", "main/ST03.MPN",
    "main/ST04.MPN", "main/ST05.MPN", "main/ST06.MPN",
};

static const char *const m_MapPaths[] = {
    "main/ST00.MAP", "main/ST01.MAP", "main/ST02.MAP", "main/ST03.MAP",
    "main/ST04.MAP", "main/ST05.MAP", "main/ST06.MAP",
};

static const char *const m_ScriptPaths[] = {
    "main/ST00.STD", "main/ST01.STD", "main/ST02.STD", "main/ST03.STD",
    "main/ST04.STD", "main/ST05.STD", "main/ST06.STD",
};

static RESULT M_LoadPatterns(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const uint16_t first, const uint16_t count, PATTERN_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result =
        Sprites_LoadPatterns(&reader, allocator, first, count, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadTiles(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    TILE_IMAGES *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadTiles(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadStage(
    VFS *const files, const STAGE stage, const ALLOCATOR *const allocator,
    GAMEPLAY_STAGE_ASSETS *const out)
{
    MUST(M_LoadPatterns(
        files, m_StagePatternPaths[stage], allocator, 0, 0, &out->patterns));
    MUST(Boss_Load(files, stage, allocator, &out->boss));
    MUST(M_LoadTiles(files, m_TilePaths[stage], allocator, &out->tiles));
    READER reader;
    MUST(Vfs_Open(files, m_MapPaths[stage], VFS_STREAM, &reader));
    RESULT result = Scripts_LoadMap(&reader, allocator, &out->map);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, m_ScriptPaths[stage], VFS_STREAM, &reader));
    result = Scripts_LoadStage(&reader, allocator, &out->script);
    Reader_Close(&reader);
    MUST(result);
    MUST(Scripts_ValidateStage(&out->script, &out->map));
    if (stage == STAGE_FIVE) {
        MUST(Vfs_Open(files, "main/ST04.CDG", VFS_STREAM, &reader));
        result = Sprites_LoadCdg(&reader, allocator, &out->stars);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->stars.width != 96 || out->stars.height != 80
                || out->stars.count != 1 || out->stars.layout != CDG_COLORS,
            "Invalid Stage 5 star bank");
    }
    return OK;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, "main/GAMEFT.BFT", VFS_STREAM, &reader));
    BFNT gaiji;
    RESULT result = Bfnt_Load(&reader, &g_HeapAllocator, &gaiji);
    Reader_Close(&reader);
    MUST(result);
    result = Fonts_LoadGaiji(&gaiji, out->gaiji);
    Mem_Free((void *)gaiji.pixels);
    MUST(result);
    MUST(Pictures_LoadPalette(files, "main/EYE.RGB", out->eye_palette));
    for (size_t i = 0; i < ARRAY_SIZE(out->eyes); i++) {
        MUST(Vfs_Open(files, m_EyePaths[i], VFS_STREAM, &reader));
        result = Sprites_LoadCdg(&reader, allocator, &out->eyes[i]);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->eyes[i].width != 384 || out->eyes[i].height != 176
                || out->eyes[i].count != 1 || out->eyes[i].layout != CDG_COLORS,
            "Invalid MAIN eye geometry or layout");
    }
    for (size_t i = 0; i < ARRAY_SIZE(out->heroes); i++) {
        MUST(M_LoadPatterns(
            files, m_HeroPaths[i], allocator, 0, 0, &out->heroes[i]));
        FAIL_IF(
            out->heroes[i].width != 32 || out->heroes[i].height != 48
                || out->heroes[i].count != 3,
            "Invalid MAIN hero bank");
    }
    MUST(M_LoadPatterns(files, "main/MIKOD.BFT", allocator, 0, 0, &out->death));
    MUST(M_LoadPatterns(
        files, "main/MIKO32.BFT", allocator, 16, 8, &out->large_patterns));
    MUST(M_LoadPatterns(
        files, "main/MIKO16.BFT", allocator, 0, 92, &out->small_patterns));
    FAIL_IF(
        out->death.width != 48 || out->death.height != 48
            || out->death.count != 1 || out->large_patterns.width != 32
            || out->large_patterns.height != 32
            || out->large_patterns.count != 24
            || out->small_patterns.width != 16
            || out->small_patterns.height != 16
            || out->small_patterns.count != 100,
        "Invalid MAIN shared pattern banks");
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        MUST(Bomb_Load(
            files, character, &out->small_patterns, allocator,
            &out->bombs[character]));
    }
    MUST(Hud_Load(font, allocator, &out->hud));
    MUST(Transition_Load(files, font, allocator, &out->transition));
    MUST(StageBonus_Load(font, allocator, &out->bonus));
    for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
        MUST(M_LoadStage(files, stage, allocator, &out->stages[stage]));
    }
    MUST(M_LoadTiles(
        files, "main/ST10.MPN", allocator, &out->marisa_stage_one_tiles));
    MUST(Scripts_ValidateStage(&out->stages[0].script, &out->stages[0].map));
    FAIL_IF(
        out->marisa_stage_one_tiles.count
            < out->stages[0].map.required_tile_count,
        "Marisa stage map references missing tiles");
    for (size_t i = 0; i < ARRAY_SIZE(out->demos); i++) {
        MUST(Vfs_Open(files, m_DemoPaths[i], VFS_STREAM, &reader));
        result = Scripts_LoadDemo(&reader, allocator, &out->demos[i]);
        Reader_Close(&reader);
        MUST(result);
    }
    return OK;
}

RESULT GameplayAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        GameplayAssets_Free(out, allocator);
        return result;
    }
    out->font = font;
    return OK;
}

void GameplayAssets_Free(
    GAMEPLAY_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    for (size_t i = 0; i < ARRAY_SIZE(assets->eyes); i++) {
        Sprites_Free(&assets->eyes[i], allocator);
    }
    for (size_t i = 0; i < ARRAY_SIZE(assets->heroes); i++) {
        Sprites_FreePatterns(&assets->heroes[i], allocator);
        Bomb_Free(&assets->bombs[i], allocator);
    }
    Sprites_FreePatterns(&assets->death, allocator);
    Sprites_FreePatterns(&assets->large_patterns, allocator);
    Sprites_FreePatterns(&assets->small_patterns, allocator);
    Hud_Free(&assets->hud, allocator);
    Transition_Free(&assets->transition, allocator);
    StageBonus_Free(&assets->bonus, allocator);
    for (size_t i = 0; i < ARRAY_SIZE(assets->stages); i++) {
        GAMEPLAY_STAGE_ASSETS *const stage = &assets->stages[i];
        Scripts_FreeStage(&stage->script, allocator);
        Scripts_FreeMap(&stage->map, allocator);
        Sprites_FreeTiles(&stage->tiles, allocator);
        Sprites_FreePatterns(&stage->patterns, allocator);
        Boss_Free(&stage->boss, allocator);
        Sprites_Free(&stage->stars, allocator);
    }
    Sprites_FreeTiles(&assets->marisa_stage_one_tiles, allocator);
    for (size_t i = 0; i < ARRAY_SIZE(assets->demos); i++) {
        Scripts_FreeDemo(&assets->demos[i], allocator);
    }
    memset(assets, 0, sizeof(*assets));
}
