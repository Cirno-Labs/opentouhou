// Implements th06/gui/state.h: answers the message queries from fake_Gui,
// records what it is asked to show there, keeps the boss in fake_GuiState
// and draws nothing.
#include "th06/gui.h"

#include "tests/th06/fakes/fake.h"

#include <SDL3/SDL.h>

GUI fake_GuiState;
const GUI *const g_Gui = &fake_GuiState;
FAKE_GUI fake_Gui;

RESULT Gui_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    return OK;
}

GUI_RESULT Gui_Update(void)
{
    return fake_Gui.result;
}

void Gui_Remove(void)
{
}

void Gui_StartMsg(const int32_t index)
{
    fake_Gui.msg_started = index;
}

bool Gui_IsMsgRunning(void)
{
    return fake_Gui.msg_running;
}

bool Gui_MsgHoldsTimeline(void)
{
    return fake_Gui.msg_holds_timeline;
}

bool Gui_IsMsgSkippable(void)
{
    return fake_Gui.msg_skippable;
}

bool Gui_IsLoadingShown(void)
{
    return false;
}

void Gui_ShowBombName(const int32_t sprite, const char *const name)
{
    fake_Gui.bomb_name_sprite = sprite;
    fake_Gui.bomb_name = name;
}

void Gui_EndBombName(void)
{
    fake_Gui.bomb_name_ends++;
}

void Gui_ShowSpellCardName(const int32_t sprite, const char *const name)
{
    fake_Gui.spell_name_count++;
    fake_Gui.spell_name_sprite = sprite;
    SDL_strlcpy(fake_Gui.spell_name, name, sizeof(fake_Gui.spell_name));
}

void Gui_EndSpellCardName(void)
{
    fake_Gui.spell_name_ends++;
}

void Gui_ShowSpellCardBonus(const int32_t bonus)
{
    fake_Gui.spell_bonus_count++;
    fake_Gui.spell_bonus = bonus;
}

void Gui_ShowBonusPopup(const int32_t bonus)
{
    fake_Gui.bonus_popup_count++;
    fake_Gui.bonus_popup = bonus;
}

void Gui_ShowFullPowerPopup(void)
{
    fake_Gui.full_power_popup_count++;
}

void Gui_ShowBoss(void)
{
    fake_GuiState.boss.present = true;
    fake_GuiState.boss.health = 1.0f;
}

void Gui_HideBoss(void)
{
    fake_GuiState.boss.present = false;
}

void Gui_ShowBossSeconds(const int32_t seconds)
{
    fake_GuiState.boss.seconds = seconds;
}

void Gui_ShowBossHealth(const float health)
{
    fake_GuiState.boss.health = health;
}

void Gui_ShowBossLives(const int32_t lives)
{
    fake_GuiState.boss.lives = lives;
}
