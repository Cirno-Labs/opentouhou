#include "th02/gameplay.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

static bool m_Paused;

void Gameplay_Begin(
    SESSION *session, const GAMEPLAY_ASSETS *assets, const DEMO_RECORD *demo,
    int32_t highest_record, bool fix_bomb_transition_overread,
    const uint8_t *bomb_transition_tail)
{
    Fake_Called("Gameplay_Begin");
    m_Paused = false;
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

bool Gameplay_IsPaused(void)
{
    return m_Paused;
}

GAMEPLAY_EVENTS Gameplay_Update(const INPUT_SAMPLE *input)
{
    Fake_Called("Gameplay_Update");
    m_Paused = Fake_GetReturn("Gameplay_Update.paused", 0) != 0;
    return (GAMEPLAY_EVENTS) {
        .result = (GAMEPLAY_RESULT)Fake_GetReturn("Gameplay_Update", 0),
        .paused = m_Paused,
        .keys = (uint16_t)Fake_GetReturn("Gameplay_Update.keys", 0),
    };
}

void Gameplay_Resume(bool quit, uint16_t keys)
{
    Fake_Called("Gameplay_Resume");
    m_Paused = false;
    Fake_SetReturn("Gameplay_Update.paused", 0);
}

void Gameplay_End(void)
{
    Fake_Called("Gameplay_End");
}
