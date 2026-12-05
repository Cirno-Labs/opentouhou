#include "tests/th03/fakes/saves.h"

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
