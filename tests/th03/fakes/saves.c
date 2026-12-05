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
        settings->rank = 3;
    }
    return OK;
}

void Saves_PrepareSection(
    HIGH_SCORE_SECTION *const section, uint32_t *const seed,
    const uint8_t stage, const uint8_t credits)
{
}

RESULT Saves_LoadScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    Fake_Called("Saves_LoadScores");
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT Saves_SaveScores(VFS *const user_files, const HIGH_SCORES *const scores)
{
    Fake_Called("Saves_SaveScores");
    return OK;
}

bool Saves_CharactersUnlocked(const HIGH_SCORES *const scores)
{
    Fake_Called("Saves_CharactersUnlocked");
    return false;
}
