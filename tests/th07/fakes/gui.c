// Implements th07/gui/state.h: answers the message queries from fake_Gui,
// records what it is asked to show there and draws nothing.
#include "th07/gui.h"

#include "tests/th07/fakes/fake.h"

#include <SDL3/SDL.h>

GUI fake_GuiState;
const GUI *const g_Gui = &fake_GuiState;
FAKE_GUI fake_Gui;

RESULT Gui_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    fake_Gui.calc = calc;
    return fake_Gui.on_register != nullptr ? fake_Gui.on_register() : OK;
}

GUI_RESULT Gui_Update(void)
{
    return fake_Gui.result;
}

void Gui_ShowNextStage(void)
{
    fake_Gui.next_stage_shown++;
}

void Gui_Remove(void)
{
    if (fake_Gui.on_remove != nullptr) {
        fake_Gui.on_remove();
    }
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
    return fake_Gui.loading_shown;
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

void Gui_ShowCherryFullPopup(const int32_t cherry)
{
    fake_Gui.cherry_full_popup_count++;
    fake_Gui.cherry_full_popup = cherry;
}

void Gui_ShowBorderStartPopup(void)
{
    fake_Gui.border_start_popup_count++;
}

void Gui_ShowBorderBonusPopup(const int32_t points)
{
    fake_Gui.border_bonus_popup_count++;
    fake_Gui.border_bonus_popup = points;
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

void Gui_ClearBossSections(void)
{
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        fake_GuiState.boss.sections[i].end = 0.0f;
        fake_GuiState.boss.sections[i].start = 0.0f;
    }
}

void Gui_ShowBossSection(
    const int32_t index, const float end, const float start,
    const int32_t color)
{
    fake_GuiState.boss.sections[index].end = end;
    fake_GuiState.boss.sections[index].start = start;
    fake_GuiState.boss.sections[index].color = color;
}
