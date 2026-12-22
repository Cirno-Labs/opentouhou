#include "th10/menu.h"

#include "th10/buttons.h"
#include "th10/game_time.h"

#include <string.h>

#define M_LAYER 15

static MENU m_Menu;
const MENU *const g_Menu = &m_Menu;

static bool M_IsDisabled(const MENU_CURSOR *const cursor, const int32_t entry)
{
    for (int32_t i = 0; i < cursor->disabled_count; i++) {
        if (cursor->disabled[i] == entry) {
            return true;
        }
    }
    return false;
}

// Moves the cursor one entry back while a button of back repeats and one
// forward while a button of forward repeats, and returns whether it moved.
static bool M_MoveByButtons(const uint16_t back, const uint16_t forward)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    cursor->previous = cursor->selection;
    if (Buttons_IsRepeated(back)) {
        Menu_MoveCursorBy(-1);
    }
    if (Buttons_IsRepeated(forward)) {
        Menu_MoveCursorBy(1);
    }
    return cursor->previous != cursor->selection;
}

void Menu_Clear(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    FrameTimer_Reset(&m_Menu.timer);
}

void Menu_BeginCalc(void)
{
    m_Menu.ran = false;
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

void Menu_EndScreen(void)
{
    FrameTimer_Tick(&m_Menu.timer, GameTime_GetSpeed());
    m_Menu.ran = true;
}

void Menu_SaveDifficulty(const int32_t difficulty)
{
    m_Menu.saved_difficulty = difficulty;
}

void Menu_Spawn(const int32_t script)
{
    m_Menu.sprites[script] =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, MENU_ANM_SLOT, script, M_LAYER);
}

bool Menu_IsShown(const int32_t script)
{
    return Anm_Find(m_Menu.sprites[script]) != nullptr;
}

void Menu_Interrupt(const int32_t script, const int16_t interrupt)
{
    Anm_Interrupt(m_Menu.sprites[script], interrupt);
}

void Menu_InterruptNow(const int32_t script, const int16_t interrupt)
{
    Anm_InterruptNow(m_Menu.sprites[script], interrupt);
}

void Menu_Release(const int32_t script)
{
    Anm_Interrupt(m_Menu.sprites[script], 1);
    m_Menu.sprites[script] = 0;
}

ANM_VM *Menu_FindChild(const int32_t script, const int32_t child)
{
    ANM_VM *vm = Anm_Find(m_Menu.sprites[script]);
    const ANM_FILE *const file = Anm_GetFile(MENU_ANM_SLOT);
    if (file == nullptr || child < 0 || child >= file->script_count) {
        return nullptr;
    }
    for (; vm != nullptr; vm = vm->next_child) {
        if (vm->script == &file->scripts[child]) {
            return vm;
        }
    }
    return nullptr;
}

void Menu_SetCount(const int32_t count)
{
    m_Menu.cursor.count = count;
}

void Menu_Select(const int32_t entry)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    if (cursor->count != 0 && entry >= cursor->count) {
        cursor->selection = cursor->count - 1;
    } else {
        cursor->selection = entry;
    }
}

void Menu_Disable(const int32_t entry)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    if (cursor->disabled_count < MENU_CURSOR_DEPTH) {
        cursor->disabled[cursor->disabled_count++] = entry;
    }
}

void Menu_SetClamp(const bool clamp)
{
    m_Menu.cursor.clamp = clamp;
}

void Menu_MoveCursorBy(const int32_t delta)
{
    MENU_CURSOR *const cursor = &m_Menu.cursor;
    const int32_t count = cursor->count;
    if (count <= 0) {
        return;
    }
    // Every entry disabled would never stop; one round of steps is enough
    // to pass all the others.
    for (int32_t step = 0; step <= count; step++) {
        int32_t selection = cursor->selection + delta;
        if (!cursor->clamp) {
            selection = ((selection % count) + count) % count;
        } else if (selection >= count) {
            selection = count - 1;
        } else if (selection < 0) {
            selection = 0;
        }
        cursor->selection = selection;
        if (!M_IsDisabled(cursor, selection)) {
            return;
        }
    }
}

bool Menu_MoveCursor(void)
{
    return M_MoveByButtons(BUTTONS_MASK_up, BUTTONS_MASK_down);
}

bool Menu_MoveCursorLR(void)
{
    return M_MoveByButtons(BUTTONS_MASK_left, BUTTONS_MASK_right);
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
    cursor->disabled_count = 0;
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
    cursor->disabled_count = 0;
}
