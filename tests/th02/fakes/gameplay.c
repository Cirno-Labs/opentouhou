#include "th02/gameplay/gameplay.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

void Gameplay_Begin(
    TH02_SESSION *session, const GAMEPLAY_ASSETS *assets,
    const GAMEPLAY_MUSIC *music, const DEMO_RECORD *demo,
    int32_t highest_record, bool fix_bomb_transition_overread,
    const uint8_t *bomb_transition_tail)
{
    Fake_Called("Gameplay_Begin");
}

void Gameplay_BeginStage(
    const STAGE_ASSETS *stage, const PATTERN_BANK *patterns,
    const BOMB_ASSETS *bomb)
{
    Fake_Called("Gameplay_BeginStage");
}

void Gameplay_EndCredit(bool resume)
{
    Fake_Called("Gameplay_EndCredit");
}

GAMEPLAY_RESULT Gameplay_Update(const TH02_INPUT *input)
{
    Fake_Called("Gameplay_Update");
    return (GAMEPLAY_RESULT)Fake_GetReturn("Gameplay_Update", 0);
}

void Gameplay_Shutdown(void)
{
    Fake_Called("Gameplay_Shutdown");
}

void Gameplay_SelectPatterns(const PATTERN_BANK *patterns)
{
    Fake_Called("Gameplay_SelectPatterns");
}

RESULT Gameplay_CopyPage(uint8_t destination)
{
    Fake_Called("Gameplay_CopyPage");
    return Fake_GetReturn("Gameplay_CopyPage", 0) != 0
        ? FAIL("Gameplay_CopyPage fake failure")
        : OK;
}
