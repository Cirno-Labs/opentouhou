#include "tests/th09/fakes/gui_state.h"

GUI fake_GuiState;
const GUI *const g_Gui = &fake_GuiState;

static GUI_SIDE m_Sides[2];

const GUI_SIDE *const g_GuiSides = m_Sides;

RESULT Gui_Register(CHAIN_STATUS (*calc)(void *arg))
{
    return OK;
}

GUI_NEXT Gui_Update(void)
{
    return 0;
}

void Gui_Remove(void)
{
}

RESULT Gui_RegisterSide(SIDE_ID side)
{
    return OK;
}

void Gui_RemoveSide(SIDE_ID side)
{
}

void Gui_ResetRound(void)
{
}

void Gui_CountRoundWin(SIDE_ID side)
{
}

void Gui_ScoreRoundBonus(void)
{
}

void Gui_FlashOutline(SIDE_ID side)
{
}

void Gui_ShowSong(int32_t song)
{
}

void Gui_ShowEnemyMarker(SIDE_ID side, VEC3 pos)
{
}

void Gui_StartRoundSign(void)
{
}

void Gui_ShowCharge(SIDE_ID side)
{
}

void Gui_HideCharge(SIDE_ID side)
{
}

void Gui_ShowLevel(SIDE_ID side, int32_t level)
{
}

void Gui_ShowAlarm(SIDE_ID side, GUI_ALARM alarm)
{
}

void Gui_ShowCpuTimer(SIDE_ID side, int32_t frames)
{
}

void Gui_SetCpuTimer(SIDE_ID side, int32_t frames)
{
}

void Gui_ShowCpuReady(SIDE_ID side)
{
}

void Gui_ShowAttackFaces(SIDE_ID side, int32_t script)
{
}
