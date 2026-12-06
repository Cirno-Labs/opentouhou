#include "th01/score.h"

#include "tests/th01/fakes/fake.h"

#include "core/text/font_rom.h"

RESULT Score_LoadAssets(
    VFS *vfs, VFS *user_files, const FONT_ROM *rom, const ALLOCATOR *allocator,
    SCORE_ASSETS *out)
{
    Fake_Called("Score_LoadAssets");
    return OK;
}

void Score_Begin(
    const SCORE_ASSETS *assets, SCORE_CONTEXT context, int32_t difficulty,
    const HIGH_SCORE *entry)
{
    Fake_Called("Score_Begin");
}

bool Score_Tick(const INPUT_SAMPLE *input)
{
    Fake_Called("Score_Tick");
    return Fake_GetReturn("Score_Tick", false) != 0;
}

bool Score_OnInput(void)
{
    Fake_Called("Score_OnInput");
    return Fake_GetReturn("Score_OnInput", false) != 0;
}

void Score_End(void)
{
    Fake_Called("Score_End");
}

void Score_SyncSession(void)
{
    Fake_Called("Score_SyncSession");
}

RESULT Score_FlushSaves(void)
{
    Fake_Called("Score_FlushSaves");
    return OK;
}
