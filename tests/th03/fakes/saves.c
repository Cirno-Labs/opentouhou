#include "tests/th03/fakes/saves.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/saves.h"

#include <string.h>

bool fake_ImportSettings;

RESULT Saves_ImportSettings(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (fake_ImportSettings) {
        settings->music = 0;
        settings->keys = 2;
        settings->difficulty = 3;
    }
    return OK;
}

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
