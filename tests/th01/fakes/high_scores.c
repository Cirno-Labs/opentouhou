#include "th01/high_scores.h"

#include "tests/th01/fakes/fake.h"

#include "core/text/font_rom.h"

RESULT HighScores_LoadAssets(
    VFS *vfs, VFS *user_files, const FONT_ROM *rom, const ALLOCATOR *allocator,
    HIGH_SCORES_ASSETS *out)
{
    Fake_Called("HighScores_LoadAssets");
    return OK;
}

void HighScores_Begin(
    const HIGH_SCORES_ASSETS *assets, HIGH_SCORES_CONTEXT context,
    int32_t difficulty, const HIGH_SCORE *entry)
{
    Fake_Called("HighScores_Begin");
}

bool HighScores_Tick(const INPUT_SAMPLE *input)
{
    Fake_Called("HighScores_Tick");
    return Fake_GetReturn("HighScores_Tick", false) != 0;
}

bool HighScores_OnInput(void)
{
    Fake_Called("HighScores_OnInput");
    return Fake_GetReturn("HighScores_OnInput", false) != 0;
}

void HighScores_End(void)
{
    Fake_Called("HighScores_End");
}

void HighScores_SyncSession(void)
{
    Fake_Called("HighScores_SyncSession");
}

RESULT HighScores_FlushSaves(void)
{
    Fake_Called("HighScores_FlushSaves");
    return OK;
}
