#include "tests/th03/fakes/saves.h"

#include "th03/assets/saves.h"

#include <string.h>

bool fake_CharactersUnlocked;
bool fake_ImportSettings;
bool fake_ScoresFailure;

RESULT Saves_ImportSettings(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (fake_ImportSettings) {
        *settings = (SETTINGS) { .music = 0, .keys = 2, .rank = 3 };
    }
    return OK;
}

RESULT Saves_LoadScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    FAIL_IF(fake_ScoresFailure, "Invalid YUME.NEM");
    memset(out, 0, sizeof(*out));
    out->sections[0].cleared = fake_CharactersUnlocked ? 99 : 18;
    return OK;
}

bool Saves_CharactersUnlocked(const HIGH_SCORES *const scores)
{
    return scores->sections[0].cleared == 99;
}
