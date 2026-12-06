#include "th02/assets/loaders/sprites.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Sprites_LoadMarisa(
    VFS *files, const ALLOCATOR *allocator, MARISA_ASSETS *out)
{
    Fake_Called("Sprites_LoadMarisa");
    return Fake_GetReturn("Sprites_LoadMarisa", 0) != 0
        ? FAIL("Sprites_LoadMarisa fake failure")
        : OK;
}

RESULT Sprites_LoadMima(
    VFS *files, const ALLOCATOR *allocator, MIMA_ASSETS *out)
{
    Fake_Called("Sprites_LoadMima");
    return Fake_GetReturn("Sprites_LoadMima", 0) != 0
        ? FAIL("Sprites_LoadMima fake failure")
        : OK;
}

RESULT Sprites_LoadSigma(
    VFS *files, const ALLOCATOR *allocator, SIGMA_ASSETS *out)
{
    Fake_Called("Sprites_LoadSigma");
    return Fake_GetReturn("Sprites_LoadSigma", 0) != 0
        ? FAIL("Sprites_LoadSigma fake failure")
        : OK;
}

RESULT Sprites_LoadStage(
    VFS *files, uint8_t stage, const ALLOCATOR *allocator,
    PATTERN_BANK *patterns, STAGE_ASSETS *out)
{
    Fake_Called("Sprites_LoadStage");
    return Fake_GetReturn("Sprites_LoadStage", 0) != 0
        ? FAIL("Sprites_LoadStage fake failure")
        : OK;
}

RESULT Sprites_LoadGameplay(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out)
{
    Fake_Called("Sprites_LoadGameplay");
    return Fake_GetReturn("Sprites_LoadGameplay", 0) != 0
        ? FAIL("Sprites_LoadGameplay fake failure")
        : OK;
}

RESULT Sprites_LoadBomb(
    VFS *files, uint8_t shot_type, const ALLOCATOR *allocator, BOMB_ASSETS *out)
{
    Fake_Called("Sprites_LoadBomb");
    return Fake_GetReturn("Sprites_LoadBomb", 0) != 0
        ? FAIL("Sprites_LoadBomb fake failure")
        : OK;
}

void Sprites_BuildBombTail(
    const TEXT_GLYPH *glyph, bool demo, const uint8_t slack[BOMB_TAIL_SLACK],
    uint8_t out[BOMB_TAIL_SIZE])
{
    Fake_Called("Sprites_BuildBombTail");
}

void Sprites_FillDemoBombSlack(
    const PATTERN_BANK *patterns, uint8_t slack[BOMB_TAIL_SLACK])
{
    Fake_Called("Sprites_FillDemoBombSlack");
}

RESULT Sprites_LoadLogo(VFS *files, const ALLOCATOR *allocator, BFNT *out)
{
    Fake_Called("Sprites_LoadLogo");
    return Fake_GetReturn("Sprites_LoadLogo", 0) != 0
        ? FAIL("Sprites_LoadLogo fake failure")
        : OK;
}

RESULT Sprites_LoadGaiji(VFS *files, VFS_MODE mode, TEXT_GLYPH out[256])
{
    Fake_Called("Sprites_LoadGaiji");
    return Fake_GetReturn("Sprites_LoadGaiji", 0) != 0
        ? FAIL("Sprites_LoadGaiji fake failure")
        : OK;
}

RESULT Sprites_LoadScoreHeader(
    VFS *files, const ALLOCATOR *allocator, PATTERN_BANK *out)
{
    Fake_Called("Sprites_LoadScoreHeader");
    return Fake_GetReturn("Sprites_LoadScoreHeader", 0) != 0
        ? FAIL("Sprites_LoadScoreHeader fake failure")
        : OK;
}

RESULT Sprites_LoadEndingTitles(
    VFS *files, const ALLOCATOR *allocator, PATTERN_BANK *out,
    GFX_COLOR palette[16])
{
    Fake_Called("Sprites_LoadEndingTitles");
    return Fake_GetReturn("Sprites_LoadEndingTitles", 0) != 0
        ? FAIL("Sprites_LoadEndingTitles fake failure")
        : OK;
}
