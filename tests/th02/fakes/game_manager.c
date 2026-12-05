#include "th02/game_manager.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

static bool m_Paused;
// Held from GameManager_Update until a stage begins or a credit resumes.
static GAME_MANAGER_RESULT m_Result;

void GameManager_Init(const FONTS_TRAM_LOADER *font)
{
    Fake_Called("GameManager_Init");
}

void GameManager_Begin(
    SESSION *session, const GAMEPLAY_ASSETS *assets, const DEMO_RECORD *demo,
    int32_t highest_record, bool fix_bomb_transition_overread)
{
    Fake_Called("GameManager_Begin");
    m_Paused = false;
    m_Result = GAME_MANAGER_RUNNING;
}

void GameManager_BeginStage(
    const STAGE_ASSETS *stage, const PATTERN_BANK *patterns,
    const BOMB_ASSETS *bomb)
{
    Fake_Called("GameManager_BeginStage");
    m_Result = GAME_MANAGER_RUNNING;
}

void GameManager_EndCredit(bool resume)
{
    Fake_Called("GameManager_EndCredit");
    if (resume) {
        m_Result = GAME_MANAGER_RUNNING;
    }
}

bool GameManager_IsPaused(void)
{
    return m_Paused;
}

GAME_MANAGER_RESULT GameManager_GetResult(void)
{
    return (GAME_MANAGER_RESULT)Fake_GetReturn(
        "GameManager_GetResult", m_Result);
}

GAME_MANAGER_EVENTS GameManager_Update(const INPUT_SAMPLE *input)
{
    Fake_Called("GameManager_Update");
    m_Paused = Fake_GetReturn("GameManager_Update.paused", 0) != 0;
    m_Result = (GAME_MANAGER_RESULT)Fake_GetReturn("GameManager_Update", 0);
    return (GAME_MANAGER_EVENTS) {
        .result = m_Result,
        .paused = m_Paused,
        .keys = (uint16_t)Fake_GetReturn("GameManager_Update.keys", 0),
    };
}

void GameManager_Resume(bool quit, uint16_t keys)
{
    Fake_Called("GameManager_Resume");
    Fake_SetReturn("GameManager_Resume.quit", quit);
    Fake_SetReturn("GameManager_Resume.keys", keys);
    m_Paused = false;
    Fake_SetReturn("GameManager_Update.paused", 0);
}

void GameManager_End(void)
{
    Fake_Called("GameManager_End");
}
