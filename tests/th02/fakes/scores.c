#include "tests/th02/fakes/scores.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

FAKE_SCORES fake_Scores;

int32_t Scores_GetMainScore(int32_t internal_score, uint16_t continues)
{
    Fake_Called("Scores_GetMainScore");
    return (int32_t)Fake_GetReturn("Scores_GetMainScore", 0);
}

void Scores_InitEntry(void)
{
    Fake_Called("Scores_InitEntry");
}

void Scores_BeginEntry(
    HIGH_SCORE_SECTION *section, const SCORES_RUN *run, bool ending,
    const INPUT_SAMPLE *input)
{
    Fake_Called("Scores_BeginEntry");
}

SCORES_ENTRY_EVENTS Scores_UpdateEntry(const INPUT_SAMPLE *input)
{
    Fake_Called("Scores_UpdateEntry");
    return fake_Scores.entry_events;
}

void Scores_InitView(void)
{
    Fake_Called("Scores_InitView");
}

void Scores_BeginView(
    const HIGH_SCORES *scores, const SETTINGS *settings,
    const SCORES_VIEW_ASSETS *assets, uint16_t duration)
{
    Fake_Called("Scores_BeginView");
}

SCORES_VIEW_EVENTS Scores_UpdateView(uint16_t keys)
{
    Fake_Called("Scores_UpdateView");
    return (SCORES_VIEW_EVENTS) {};
}
