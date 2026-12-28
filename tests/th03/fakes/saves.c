#include "th03/assets/loaders/saves.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

void Saves_PrepareList(
    HIGH_SCORE_LIST *const list, RANDOM_STATE *const random,
    const uint8_t stage, const uint8_t credits)
{
}

RESULT Saves_LoadHighScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    Fake_Called("Saves_LoadHighScores");
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT Saves_SaveHighScores(
    VFS *const user_files, const HIGH_SCORES *const high_scores)
{
    Fake_Called("Saves_SaveHighScores");
    return OK;
}

bool Saves_AreCharactersUnlocked(const HIGH_SCORES *const high_scores)
{
    Fake_Called("Saves_AreCharactersUnlocked");
    return false;
}
