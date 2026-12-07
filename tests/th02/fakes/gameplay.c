#include "th02/gameplay.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

// Held from Gameplay_Update until a stage begins or a credit resumes.
static GAMEPLAY_RESULT m_Result;

RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out)
{
    Fake_Called("GameplayAssets_Load");
    return Fake_GetReturn("GameplayAssets_Load", 0) != 0
        ? FAIL("GameplayAssets_Load fake failure")
        : OK;
}

void Gameplay_Init(const TEXT_GLYPH *bomb_glyph)
{
    Fake_Called("Gameplay_Init");
}

void Gameplay_Begin(
    const GAMEPLAY_ASSETS *assets, const DEMO_RECORD *demo, int32_t high_score,
    bool fix_bomb_transition_overread)
{
    Fake_Called("Gameplay_Begin");
    m_Result = GAMEPLAY_RUNNING;
}

void Gameplay_BeginStage(
    const STAGE_ASSETS *stage, const PATTERN_BANK *patterns,
    const BOMB_ASSETS *bomb)
{
    Fake_Called("Gameplay_BeginStage");
    m_Result = GAMEPLAY_RUNNING;
}

void Gameplay_EndCredit(bool resume)
{
    Fake_Called("Gameplay_EndCredit");
    if (resume) {
        m_Result = GAMEPLAY_RUNNING;
    }
}

GAMEPLAY_RESULT Gameplay_GetResult(void)
{
    return (GAMEPLAY_RESULT)Fake_GetReturn("Gameplay_GetResult", m_Result);
}

GAMEPLAY_EVENTS Gameplay_Update(const INPUT_SAMPLE *input)
{
    Fake_Called("Gameplay_Update");
    const bool paused = Fake_GetReturn("Gameplay_Update.paused", 0) != 0;
    m_Result = (GAMEPLAY_RESULT)Fake_GetReturn("Gameplay_Update", 0);
    return (GAMEPLAY_EVENTS) {
        .result = m_Result,
        .paused = paused,
        .keys = (uint16_t)Fake_GetReturn("Gameplay_Update.keys", 0),
    };
}

void Gameplay_Resume(bool quit, uint16_t keys)
{
    Fake_Called("Gameplay_Resume");
    Fake_SetReturn("Gameplay_Resume.quit", quit);
    Fake_SetReturn("Gameplay_Resume.keys", keys);
    Fake_SetReturn("Gameplay_Update.paused", 0);
}

void Gameplay_End(void)
{
    Fake_Called("Gameplay_End");
}
