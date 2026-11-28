#include "tests/th02/fakes/scores.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

FAKE_SCORES fake_Scores;

int32_t Scores_MainScore(int32_t internal_score, uint16_t continues)
{
    Fake_Called("Scores_MainScore");
    return (int32_t)Fake_GetReturn("Scores_MainScore", 0);
}

uint8_t Scores_Alphabet(uint8_t col, uint8_t row)
{
    Fake_Called("Scores_Alphabet");
    return (uint8_t)Fake_GetReturn("Scores_Alphabet", 0);
}

void Scores_InitEntry(void)
{
    Fake_Called("Scores_InitEntry");
}

void Scores_BeginEntry(
    HIGH_SCORE_SECTION *section, const SCORE_RUN *run, bool ending,
    const TH02_INPUT *input)
{
    Fake_Called("Scores_BeginEntry");
}

HIGH_SCORE_ENTRY_EVENTS Scores_UpdateEntry(const TH02_INPUT *input)
{
    Fake_Called("Scores_UpdateEntry");
    return fake_Scores.entry;
}

void Scores_InitView(void)
{
    Fake_Called("Scores_InitView");
}

void Scores_BeginView(
    const HIGH_SCORES *scores, const TH02_SETTINGS *settings,
    const HIGH_SCORE_VIEW_ASSETS *assets, uint16_t duration)
{
    Fake_Called("Scores_BeginView");
}

HIGH_SCORE_VIEW_EVENTS Scores_UpdateView(uint16_t keys)
{
    Fake_Called("Scores_UpdateView");
    return (HIGH_SCORE_VIEW_EVENTS) {};
}
