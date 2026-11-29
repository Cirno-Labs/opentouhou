#include "tests/th03/fakes/saves.h"

#include "th03/assets/saves.h"

bool fake_CharactersUnlocked;

RESULT Saves_LoadUnlocks(
    VFS *const original_files, VFS *const user_files, bool *const unlocked)
{
    *unlocked = fake_CharactersUnlocked;
    return OK;
}
