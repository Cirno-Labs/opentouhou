#include "th02/assets/loaders/sprite_assets.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT SpriteAssets_LoadBfnt(
    VFS *files, const char *path, VFS_MODE mode, const ALLOCATOR *allocator,
    BFNT *out)
{
    Fake_Called("SpriteAssets_LoadBfnt");
    return Fake_GetReturn("SpriteAssets_LoadBfnt", 0) != 0
        ? FAIL("SpriteAssets_LoadBfnt fake failure")
        : OK;
}

RESULT SpriteAssets_AppendPatterns(PATTERN_BANK *bank, const BFNT *sprites)
{
    Fake_Called("SpriteAssets_AppendPatterns");
    return Fake_GetReturn("SpriteAssets_AppendPatterns", 0) != 0
        ? FAIL("SpriteAssets_AppendPatterns fake failure")
        : OK;
}

RESULT SpriteAssets_LoadMarisa(
    VFS *files, const ALLOCATOR *allocator, MARISA_ASSETS *out)
{
    Fake_Called("SpriteAssets_LoadMarisa");
    return Fake_GetReturn("SpriteAssets_LoadMarisa", 0) != 0
        ? FAIL("SpriteAssets_LoadMarisa fake failure")
        : OK;
}

RESULT SpriteAssets_LoadMima(
    VFS *files, const ALLOCATOR *allocator, MIMA_ASSETS *out)
{
    Fake_Called("SpriteAssets_LoadMima");
    return Fake_GetReturn("SpriteAssets_LoadMima", 0) != 0
        ? FAIL("SpriteAssets_LoadMima fake failure")
        : OK;
}

RESULT SpriteAssets_LoadSigma(
    VFS *files, const ALLOCATOR *allocator, SIGMA_ASSETS *out)
{
    Fake_Called("SpriteAssets_LoadSigma");
    return Fake_GetReturn("SpriteAssets_LoadSigma", 0) != 0
        ? FAIL("SpriteAssets_LoadSigma fake failure")
        : OK;
}

RESULT SpriteAssets_LoadStage(
    VFS *files, uint8_t stage, const ALLOCATOR *allocator,
    PATTERN_BANK *patterns, STAGE_ASSETS *out)
{
    Fake_Called("SpriteAssets_LoadStage");
    return Fake_GetReturn("SpriteAssets_LoadStage", 0) != 0
        ? FAIL("SpriteAssets_LoadStage fake failure")
        : OK;
}

RESULT SpriteAssets_LoadBomb(
    VFS *files, uint8_t shot_type, const ALLOCATOR *allocator, BOMB_ASSETS *out)
{
    Fake_Called("SpriteAssets_LoadBomb");
    return Fake_GetReturn("SpriteAssets_LoadBomb", 0) != 0
        ? FAIL("SpriteAssets_LoadBomb fake failure")
        : OK;
}

void SpriteAssets_BuildBombTail(
    const TEXT_GLYPH *glyph, bool demo, const uint8_t slack[BOMB_TAIL_SLACK],
    uint8_t out[BOMB_TAIL_SIZE])
{
    Fake_Called("SpriteAssets_BuildBombTail");
}

void SpriteAssets_FillDemoBombSlack(
    const PATTERN_BANK *patterns, uint8_t slack[BOMB_TAIL_SLACK])
{
    Fake_Called("SpriteAssets_FillDemoBombSlack");
}

RESULT SpriteAssets_LoadGaiji(VFS *files, VFS_MODE mode, TEXT_GLYPH out[256])
{
    Fake_Called("SpriteAssets_LoadGaiji");
    return Fake_GetReturn("SpriteAssets_LoadGaiji", 0) != 0
        ? FAIL("SpriteAssets_LoadGaiji fake failure")
        : OK;
}

RESULT SpriteAssets_LoadScoreHeader(
    VFS *files, const GFX_COLOR palette[16], const ALLOCATOR *allocator,
    PATTERN_BANK *out)
{
    Fake_Called("SpriteAssets_LoadScoreHeader");
    return Fake_GetReturn("SpriteAssets_LoadScoreHeader", 0) != 0
        ? FAIL("SpriteAssets_LoadScoreHeader fake failure")
        : OK;
}

RESULT SpriteAssets_LoadEndingTitles(
    VFS *files, const ALLOCATOR *allocator, PATTERN_BANK *out,
    GFX_COLOR palette[16])
{
    Fake_Called("SpriteAssets_LoadEndingTitles");
    return Fake_GetReturn("SpriteAssets_LoadEndingTitles", 0) != 0
        ? FAIL("SpriteAssets_LoadEndingTitles fake failure")
        : OK;
}
