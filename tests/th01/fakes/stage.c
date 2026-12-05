#include "th01/stage.h"

#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/stage.h"

#include <string.h>

STAGE_STATE fake_Stage;

const STAGE_STATE *const g_Stage = &fake_Stage;

void Stage_Init(void)
{
    Fake_Called("Stage_Init");
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    fake_Stage.first_stage = true;
}

void Stage_BeginRun(const uint32_t score, const uint8_t flip_cycle)
{
    Fake_Called("Stage_BeginRun");
    fake_Stage.score = score;
    fake_Stage.flip_cycle = flip_cycle;
}

void Stage_Enter(const BOSS boss)
{
    Fake_Called("Stage_Enter");
    fake_Stage.boss = boss;
}

void Stage_Leave(void)
{
    Fake_Called("Stage_Leave");
}

void Stage_Ready(void)
{
    Fake_Called("Stage_Ready");
}

void Stage_StartFrames(void)
{
    Fake_Called("Stage_StartFrames");
}

void Stage_EndLife(void)
{
    Fake_Called("Stage_EndLife");
}

void Stage_AdvanceFrame(void)
{
    Fake_Called("Stage_AdvanceFrame");
}

void Stage_MarkFirstStage(void)
{
    Fake_Called("Stage_MarkFirstStage");
}

void Stage_Clear(void)
{
    Fake_Called("Stage_Clear");
}

void Stage_Advance(void)
{
    Fake_Called("Stage_Advance");
}

void Stage_FinishGame(void)
{
    Fake_Called("Stage_FinishGame");
}

void Stage_BreakCombo(void)
{
    Fake_Called("Stage_BreakCombo");
    fake_Stage.combo = 0;
}

void Stage_AddScore(const uint32_t points)
{
    Fake_Called("Stage_AddScore");
    fake_Stage.score += points;
}

RESULT Stage_ValidateScoreFont(const GAME_TEXT_FONT *const font)
{
    Fake_Called("Stage_ValidateScoreFont");
    return OK;
}

void Stage_HitTestCards(void)
{
    Fake_Called("Stage_HitTestCards");
}

void Stage_UpdateCards(
    const PTN *const sprites, const GAME_TEXT_FONT *const font)
{
    Fake_Called("Stage_UpdateCards");
}

void Stage_UpdateObstacles(const PTN *const sprites, const bool reset)
{
    Fake_Called("Stage_UpdateObstacles");
}

void StageOrb_Init(void)
{
    Fake_Called("StageOrb_Init");
}

bool Stage_BeginOrbComposite(
    const PTN *const sprites, const GAME_TEXT_FONT *const font,
    const PELLET_ASSETS *const pellet_assets)
{
    Fake_Called("Stage_BeginOrbComposite");
    return Fake_GetReturn("Stage_BeginOrbComposite", false) != 0;
}

bool Stage_ResumeOrbComposite(
    const PTN *const sprites, const GAME_TEXT_FONT *const font,
    const PELLET_ASSETS *const pellet_assets)
{
    Fake_Called("Stage_ResumeOrbComposite");
    return Fake_GetReturn("Stage_ResumeOrbComposite", false) != 0;
}
