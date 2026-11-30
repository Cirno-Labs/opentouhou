#include "tests/th03/fakes/saves.h"

#include "th03/assets/saves.h"

bool fake_CharactersUnlocked;
bool fake_ImportSettings;

RESULT Saves_ImportSettings(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (fake_ImportSettings) {
        *settings = (SETTINGS) { .music = 0, .keys = 2, .rank = 3 };
    }
    return OK;
}

RESULT Saves_LoadUnlocks(
    VFS *const original_files, VFS *const user_files, bool *const unlocked)
{
    *unlocked = fake_CharactersUnlocked;
    return OK;
}
