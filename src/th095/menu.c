#include "th095/menu.h"

#include "th095/buttons.h"
#include "th095/game_time.h"

#include "core/base/utils.h"

#include <string.h>

// Counts the title calcs between two streaks.
#define M_STREAK_INTERVAL 5
#define M_BACKGROUND_WIDTH 512.0f
// title_v.anm's script of the version sprite.
#define M_V_SCRIPT 0
// The entry count of a cleared cursor, before a screen sets its own.
#define M_DEFAULT_COUNT 999
#define M_FADE_OUT 1
#define M_LOGO_RESTORE 2
#define M_LOGO_SUBMENU 3

static const MENU_SCRIPT m_Logos[] = {
    MENU_SCRIPT_LOGO,
    MENU_SCRIPT_SUBTITLE,
};

static MENU m_Menu;
const MENU *const g_Menu = &m_Menu;

static void M_Join(const int32_t left_script, const int32_t right_script)
{
    const ANM_VM *const left = Menu_Find(left_script);
    ANM_VM *const right = Menu_Find(right_script);
    if (left == nullptr || right == nullptr) {
        return;
    }
    right->pos = left->pos;
    right->pos.x += M_BACKGROUND_WIDTH;
    right->color = left->color;
}

void Menu_Clear(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    FrameTimer_Reset(&m_Menu.timer);
    FrameTimer_Reset(&m_Menu.title_timer);
    m_Menu.cursor.count = M_DEFAULT_COUNT;
}

void Menu_SetScreen(const MENU_SCREEN screen)
{
    m_Menu.screen = screen;
    Menu_SetPhase(0);
}

void Menu_SetPhase(const int32_t phase)
{
    m_Menu.phase = phase;
    FrameTimer_Reset(&m_Menu.timer);
}

void Menu_ContinuePhase(const int32_t phase)
{
    m_Menu.phase = phase;
}

void Menu_EndScreen(void)
{
    M_Join(MENU_SCRIPT_BACKGROUND_LEFT, MENU_SCRIPT_BACKGROUND_RIGHT);
    M_Join(MENU_SCRIPT_SUBMENU_LEFT, MENU_SCRIPT_SUBMENU_RIGHT);
    if (m_Menu.title_timer.current % M_STREAK_INTERVAL == 0) {
        Anm_Spawn(MENU_ANM_SLOT, MENU_SCRIPT_STREAK);
    }
    const float speed = GameTime_GetSpeed();
    FrameTimer_Tick(&m_Menu.timer, speed);
    FrameTimer_Tick(&m_Menu.title_timer, speed);
}

void Menu_Spawn(const int32_t script)
{
    m_Menu.sprites[script] = Anm_Spawn(MENU_ANM_SLOT, script);
}

void Menu_SpawnAt(const int32_t script, const VEC3 pos)
{
    m_Menu.sprites[script] = Anm_SpawnAt(MENU_ANM_SLOT, script, pos);
}

void Menu_SpawnVersion(void)
{
    m_Menu.version = Anm_Spawn(MENU_V_ANM_SLOT, M_V_SCRIPT);
}

void Menu_SetTimer(const int32_t calc)
{
    FrameTimer_Set(&m_Menu.timer, calc);
}

void Menu_Remove(const int32_t script)
{
    Anm_Remove(&m_Menu.sprites[script]);
}

ANM_VM *Menu_Find(const int32_t script)
{
    return Anm_Find(m_Menu.sprites[script]);
}

void Menu_Interrupt(const int32_t script, const int16_t interrupt)
{
    Anm_Interrupt(m_Menu.sprites[script], interrupt);
}

void Menu_InterruptVersion(const int16_t interrupt)
{
    Anm_Interrupt(m_Menu.version, interrupt);
}

static void M_InterruptLogos(const int16_t interrupt)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Logos); i++) {
        Menu_Interrupt(m_Logos[i], interrupt);
    }
    Menu_InterruptVersion(interrupt);
    Menu_Interrupt(MENU_SCRIPT_COPYRIGHT, interrupt);
}

void Menu_EnterSubmenu(const int32_t heading)
{
    Menu_Spawn(MENU_SCRIPT_SUBMENU_LEFT);
    Menu_Spawn(MENU_SCRIPT_SUBMENU_RIGHT);
    Menu_Spawn(heading);
    M_InterruptLogos(M_LOGO_SUBMENU);
}

void Menu_LeaveSubmenu(const int32_t heading)
{
    Menu_Interrupt(MENU_SCRIPT_SUBMENU_LEFT, M_FADE_OUT);
    Menu_Interrupt(MENU_SCRIPT_SUBMENU_RIGHT, M_FADE_OUT);
    Menu_Spawn(MENU_SCRIPT_BACKGROUND_LEFT);
    Menu_Spawn(MENU_SCRIPT_BACKGROUND_RIGHT);
    Menu_Interrupt(heading, M_FADE_OUT);
    M_InterruptLogos(M_LOGO_RESTORE);
}

void Menu_SetCount(const int32_t count)
{
    m_Menu.cursor.count = count;
}

void Menu_Select(const int32_t entry)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    if (cursor->count == 0) {
        cursor->selection = entry;
    } else if (entry >= cursor->count) {
        cursor->selection = cursor->count - 1;
    } else {
        cursor->selection = entry < 0 ? 0 : entry;
    }
}

void Menu_MoveCursorBy(const int32_t delta)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    const int32_t count = cursor->count;
    if (count > 0) {
        cursor->selection =
            ((cursor->selection + delta) % count + count) % count;
    }
}

static bool M_MoveBy(bool (*const test)(uint16_t))
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    cursor->previous = cursor->selection;
    if (test(BUTTONS_MASK_up)) {
        Menu_MoveCursorBy(-1);
    }
    if (test(BUTTONS_MASK_down)) {
        Menu_MoveCursorBy(1);
    }
    return cursor->previous != cursor->selection;
}

bool Menu_MoveCursor(void)
{
    return M_MoveBy(Buttons_IsRepeated);
}

bool Menu_MoveCursorOnPress(void)
{
    return M_MoveBy(Buttons_IsPressed);
}

void Menu_Push(void)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    cursor->way_back_selection[cursor->depth] = cursor->selection;
    cursor->way_back_count[cursor->depth] = cursor->count;
    cursor->depth++;
    if (cursor->depth >= MENU_CURSOR_DEPTH) {
        cursor->depth = MENU_CURSOR_DEPTH - 1;
    }
}

void Menu_Pop(void)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    cursor->depth--;
    if (cursor->depth < 0) {
        cursor->depth = 0;
    }
    cursor->selection = cursor->way_back_selection[cursor->depth];
    cursor->count = cursor->way_back_count[cursor->depth];
}
