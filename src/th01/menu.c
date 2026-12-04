#include "th01/menu.h"

#include "pc98/zun/master_rng.h"

#include <string.h>

static MENU m_Menu;

const MENU *const g_Menu = &m_Menu;

void Menu_Reset(const int32_t music_mode)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    m_Menu.random = 1;
    m_Menu.option_item_count = 4;
    m_Menu.music_mode = music_mode;
}

void Menu_CountVsync(void)
{
    m_Menu.count1++;
}

void Menu_ClearVsync(void)
{
    m_Menu.count1 = 0;
}

uint16_t Menu_NextRandom(void)
{
    return MasterRng_Next(&m_Menu.random);
}

void Menu_AdvanceFrame(void)
{
    m_Menu.frame_rand++;
}

void Menu_EnterMain(void)
{
    m_Menu.random = m_Menu.frame_rand;
    m_Menu.entering = true;
    m_Menu.in_main = true;
}

void Menu_LeaveMain(void)
{
    m_Menu.in_main = false;
}

void Menu_EnterPage(const int32_t selection)
{
    m_Menu.entering = true;
    m_Menu.selection = selection;
}

bool Menu_TakeEntering(void)
{
    const bool entering = m_Menu.entering;
    m_Menu.entering = false;
    return entering;
}

void Menu_SettlePage(const int32_t count, const bool drop_confirm)
{
    m_Menu.selection = 0;
    m_Menu.option_item_count = count;
    if (drop_confirm) {
        m_Menu.input.ok = false;
        m_Menu.input.shot = false;
    }
}

void Menu_Sense(
    const INPUT_SAMPLE *const raw, const MENU_INPUT_KIND kind,
    const int32_t count, const int32_t current)
{
    m_Menu.selection =
        GameInput_SenseMenu(&m_Menu.input, raw, kind, count, current);
}

bool Menu_PressLeft(const int32_t page)
{
    const bool pressed = m_Menu.input.left && !m_Menu.left_locked[page];
    m_Menu.left_locked[page] = m_Menu.input.left;
    return pressed;
}

bool Menu_PressRight(const int32_t page)
{
    const bool pressed = m_Menu.input.right && !m_Menu.right_locked[page];
    m_Menu.right_locked[page] = m_Menu.input.right;
    return pressed;
}

bool Menu_LatchConfirm(const bool confirm)
{
    const bool held = m_Menu.confirm_locked;
    m_Menu.confirm_locked = confirm;
    return held;
}

void Menu_SetTrack(const int32_t track)
{
    m_Menu.track = track;
}

void Menu_CountTrackStart(void)
{
    m_Menu.track_starts++;
}

void Menu_SetMusicMode(const int32_t music_mode)
{
    m_Menu.music_mode = music_mode;
}
