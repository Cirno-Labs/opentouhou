// Implements th07/screens/result/records.h: records the spell card calls in
// fake_ResultRecords, answers the spell card record from there and keeps
// no records.
#include "tests/th07/fakes/fake.h"
#include "th07/screens/result/records.h"

#include <SDL3/SDL.h>

FAKE_RESULT_RECORDS fake_ResultRecords;

void ResultScreen_AddSpellCardAttempt(
    const int32_t index, const char *const name)
{
    fake_ResultRecords.attempt_count++;
    fake_ResultRecords.attempt_index = index;
    SDL_strlcpy(
        fake_ResultRecords.attempt_name, name,
        sizeof(fake_ResultRecords.attempt_name));
}

void ResultScreen_AddSpellCardCapture(const int32_t index, const int32_t bonus)
{
    fake_ResultRecords.capture_count++;
    fake_ResultRecords.capture_index = index;
    fake_ResultRecords.capture_bonus = bonus;
}

void ResultScreen_GetSpellCardRecord(
    const int32_t index, int32_t *const captures, int32_t *const attempts)
{
    *captures = fake_ResultRecords.captures;
    *attempts = fake_ResultRecords.attempts;
}

void ResultScreen_LoadGameRecords(void)
{
    if (fake_ResultRecords.on_load_game_records != nullptr) {
        fake_ResultRecords.on_load_game_records();
    }
}

void ResultScreen_LoadTitleRecords(void)
{
}

void ResultScreen_LoadPlayStats(void)
{
}

void ResultScreen_SaveScore(void)
{
    if (fake_ResultRecords.on_save_score != nullptr) {
        fake_ResultRecords.on_save_score();
    }
}
