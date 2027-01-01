// Fakes th11/gui/state.h, logging its calls.
#include "tests/th11/fakes/fake.h"
#include "th11/gui/state.h"

bool fake_GuiMsgRunning;
bool fake_GuiStageClearHeld;
int32_t fake_GuiStageClearTicks;
int32_t fake_GuiLoadingUpdates;
int32_t fake_GuiScoreUpdates;
bool fake_GuiNewRun;
bool fake_GuiReplayPractice;

RESULT Gui_Register(const VEC3 *const player_pos)
{
    Fake_Log("gui");
    return OK;
}

void Gui_Remove(const bool keep_stage_resources)
{
    Fake_Log("~gui");
}

void Gui_EndStage(void)
{
    Fake_Log("gui.end");
}

RESULT Gui_LoadStage(void)
{
    Fake_Log("gui.load");
    return OK;
}

void Gui_StartStage(const bool skip_logo, const bool new_run)
{
    fake_GuiNewRun = new_run;
    Fake_Log("gui.start");
}

void Gui_SetEnabled(const bool enabled)
{
}

void Gui_SetReplayPractice(const bool practice)
{
    fake_GuiReplayPractice = practice;
}

void Gui_SetEnemyAnmSlot(const int32_t slot)
{
    g_FakeLog.enemy_anm_slot = slot;
}

void Gui_UpdateScore(void)
{
    fake_GuiScoreUpdates++;
}

void Gui_EndCaption(void)
{
}

bool Gui_IsMsgRunning(void)
{
    return fake_GuiMsgRunning;
}

void Gui_EndStageClear(void)
{
    fake_GuiStageClearHeld = false;
}

void Gui_TickStageClear(void)
{
    fake_GuiStageClearTicks++;
}

void Gui_UpdateLoading(void)
{
    fake_GuiLoadingUpdates++;
}

bool Gui_IsStageClearHeld(void)
{
    return fake_GuiStageClearHeld;
}
