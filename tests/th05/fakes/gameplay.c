#include "tests/th05/fakes/gameplay.h"

GAMEPLAY fake_Gameplay;
const GAMEPLAY *const g_Gameplay = &fake_Gameplay;

RESULT Gameplay_Begin(const GAMEPLAY_ASSETS *assets)
{
    return OK;
}

RESULT Gameplay_Update(const INPUT_SAMPLE *sample)
{
    return OK;
}

void Gameplay_ResumePause(bool quit)
{
}

void Gameplay_ResumeGameOver(void)
{
}

void Gameplay_GetStatistics(RUN_STATISTICS *out)
{
}

void Gameplay_ResumeDialogue(void)
{
}

RESULT Gameplay_ClearStagePatterns(void)
{
    return OK;
}

RESULT Gameplay_AppendBossPatterns(uint8_t bank)
{
    return OK;
}

BOSS_SURVIVOR Gameplay_GetSurvivor(void)
{
    return 0;
}

void Gameplay_End(void)
{
}

const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void)
{
    return nullptr;
}
