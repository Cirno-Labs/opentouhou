#include "tests/th03/fakes/saves.h"

#include "th03/assets/loaders/saves.h"

#include <string.h>

bool fake_CharactersUnlocked;
bool fake_ImportSettings;
bool fake_ScoresFailure;
uint32_t fake_ScoresSaved;
uint32_t fake_SavedScore;
char fake_SavedName[9];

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

RESULT Saves_LoadScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    FAIL_IF(fake_ScoresFailure, "Invalid YUME.NEM");
    memset(out, 0, sizeof(*out));
    for (size_t rank = 0; rank < HIGH_SCORES_SECTIONS; rank++) {
        for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
            memset(
                out->sections[rank].records[place].name, '.',
                HIGH_SCORES_NAME_LENGTH);
            out->sections[rank].records[place].score =
                1000 - (uint32_t)place * 100;
            out->sections[rank].records[place].stage = 1;
        }
    }
    out->sections[0].cleared = fake_CharactersUnlocked ? 99 : 18;
    return OK;
}

bool Saves_CharactersUnlocked(const HIGH_SCORES *const scores)
{
    return scores->sections[0].cleared == 99;
}

RESULT Saves_SaveScores(VFS *const user_files, const HIGH_SCORES *const scores)
{
    fake_ScoresSaved++;
    fake_SavedScore = scores->sections[0].records[0].score;
    memcpy(
        fake_SavedName, scores->sections[0].records[0].name,
        sizeof(fake_SavedName));
    return OK;
}

void Saves_PrepareSection(
    HIGH_SCORE_SECTION *const section, uint32_t *const seed,
    const uint8_t stage, const uint8_t credits)
{
}
