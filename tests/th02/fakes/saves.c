#include "tests/th02/fakes/saves.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

FAKE_SAVES fake_Saves;

void Saves_GetClears(const HIGH_SCORES *high_scores, CLEARS *out)
{
    Fake_Called("Saves_GetClears");
    *out = fake_Saves.clears;
}

int8_t Saves_MarkClear(
    HIGH_SCORES *high_scores, uint8_t shot_type, bool extra,
    uint16_t continues_used)
{
    Fake_Called("Saves_MarkClear");
    return (int8_t)Fake_GetReturn("Saves_MarkClear", 0);
}

RESULT Saves_LoadHighScores(
    VFS *original_files, VFS *user_files, HIGH_SCORES *out)
{
    Fake_Called("Saves_LoadHighScores");
    return Fake_GetReturn("Saves_LoadHighScores", 0) != 0
        ? FAIL("Saves_LoadHighScores fake failure")
        : OK;
}

RESULT Saves_SaveHighScores(VFS *user_files, const HIGH_SCORES *high_scores)
{
    Fake_Called("Saves_SaveHighScores");
    fake_Saves.written = *high_scores;
    return Fake_GetReturn("Saves_SaveHighScores", 0) != 0
        ? FAIL("Saves_SaveHighScores fake failure")
        : OK;
}

RESULT Saves_ImportSettings(
    VFS *original_files, const VFS *user_files, SETTINGS *settings)
{
    Fake_Called("Saves_ImportSettings");
    return Fake_GetReturn("Saves_ImportSettings", 0) != 0
        ? FAIL("Saves_ImportSettings fake failure")
        : OK;
}
