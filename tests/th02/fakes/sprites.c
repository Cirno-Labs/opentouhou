#include "th02/assets/sprites.h"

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

void Sprites_FreeMarisa(MARISA_ASSETS *assets)
{
    Fake_Called("Sprites_FreeMarisa");
}

RESULT Sprites_LoadMima(
    VFS *files, const ALLOCATOR *allocator, MIMA_ASSETS *out)
{
    Fake_Called("Sprites_LoadMima");
    return Fake_GetReturn("Sprites_LoadMima", 0) != 0
        ? FAIL("Sprites_LoadMima fake failure")
        : OK;
}

void Sprites_FreeMima(MIMA_ASSETS *assets)
{
    Fake_Called("Sprites_FreeMima");
}

RESULT Sprites_LoadSigma(
    VFS *files, const ALLOCATOR *allocator, SIGMA_ASSETS *out)
{
    Fake_Called("Sprites_LoadSigma");
    return Fake_GetReturn("Sprites_LoadSigma", 0) != 0
        ? FAIL("Sprites_LoadSigma fake failure")
        : OK;
}

void Sprites_FreeSigma(SIGMA_ASSETS *assets)
{
    Fake_Called("Sprites_FreeSigma");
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

void Sprites_FreeStage(STAGE_ASSETS *assets)
{
    Fake_Called("Sprites_FreeStage");
}

RESULT Sprites_LoadBullets(VFS *files, BULLET_IMAGES *out)
{
    Fake_Called("Sprites_LoadBullets");
    return Fake_GetReturn("Sprites_LoadBullets", 0) != 0
        ? FAIL("Sprites_LoadBullets fake failure")
        : OK;
}

RESULT Sprites_LoadSparks(VFS *files, SPARK_IMAGES *out)
{
    Fake_Called("Sprites_LoadSparks");
    return Fake_GetReturn("Sprites_LoadSparks", 0) != 0
        ? FAIL("Sprites_LoadSparks fake failure")
        : OK;
}

RESULT Sprites_LoadPointNumbers(VFS *files, POINT_NUMBER_FONT *out)
{
    Fake_Called("Sprites_LoadPointNumbers");
    return Fake_GetReturn("Sprites_LoadPointNumbers", 0) != 0
        ? FAIL("Sprites_LoadPointNumbers fake failure")
        : OK;
}

RESULT Sprites_LoadGameplay(
    VFS *files, const ALLOCATOR *allocator, GAMEPLAY_ASSETS *out)
{
    Fake_Called("Sprites_LoadGameplay");
    return Fake_GetReturn("Sprites_LoadGameplay", 0) != 0
        ? FAIL("Sprites_LoadGameplay fake failure")
        : OK;
}

void Sprites_FreeGameplay(GAMEPLAY_ASSETS *assets)
{
    Fake_Called("Sprites_FreeGameplay");
}

RESULT Sprites_LoadBomb(
    VFS *files, uint8_t shot_type, const ALLOCATOR *allocator, BOMB_ASSETS *out)
{
    Fake_Called("Sprites_LoadBomb");
    return Fake_GetReturn("Sprites_LoadBomb", 0) != 0
        ? FAIL("Sprites_LoadBomb fake failure")
        : OK;
}

void Sprites_FreeBomb(BOMB_ASSETS *assets)
{
    Fake_Called("Sprites_FreeBomb");
}

void Sprites_BuildBombTail(
    const TRAM_FONT *font, bool demo, const uint8_t slack[BOMB_TAIL_SLACK],
    uint8_t out[BOMB_TAIL_SIZE])
{
    Fake_Called("Sprites_BuildBombTail");
}

void Sprites_DemoBombSlack(
    const PATTERN_BANK *patterns, uint8_t slack[BOMB_TAIL_SLACK])
{
    Fake_Called("Sprites_DemoBombSlack");
}

RESULT Sprites_LoadLogo(VFS *files, const ALLOCATOR *allocator, BFNT *out)
{
    Fake_Called("Sprites_LoadLogo");
    return Fake_GetReturn("Sprites_LoadLogo", 0) != 0
        ? FAIL("Sprites_LoadLogo fake failure")
        : OK;
}

RESULT Sprites_LoadGaiji(VFS *files, VFS_MODE mode, GAIJI *out)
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
