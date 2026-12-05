#include "th01/menu.h"

#include "th01/input.h"

#include "core/base/assert.h"

#include <string.h>

static MENU m_Menu;
static int8_t m_Count;
static uint8_t m_Skip;
// Up and down of the last update, of the main page and of the other pages.
static bool m_PreviousUp[2];
static bool m_PreviousDown[2];
// Left and right of each page's last update.
static bool m_PreviousLeft[MENU_PAGE_COUNT];
static bool m_PreviousRight[MENU_PAGE_COUNT];
static bool m_Resumed;

const MENU *const g_Menu = &m_Menu;

static void M_Move(const int8_t delta)
{
    do {
        m_Menu.selection =
            (int8_t)((m_Menu.selection + m_Count + delta) % m_Count);
    } while ((m_Skip & (1u << m_Menu.selection)) != 0);
}

// Returns whether the key is down now and was not in the last update, and
// keeps it as the last update's.
static bool M_Press(bool *const previous, const bool down)
{
    const bool pressed = down && !*previous;
    *previous = down;
    return pressed;
}

void Menu_Begin(
    const MENU_PAGE page, const int8_t count, const int8_t selection,
    const uint8_t skip, const bool input_allowed)
{
    ASSERT(page > MENU_PAGE_NONE && page < MENU_PAGE_COUNT);
    ASSERT(count > 0 && count <= 8);
    ASSERT(selection >= 0 && selection < count);
    m_Menu.page = page;
    m_Menu.selection = selection;
    m_Menu.gates[page] = (MENU_GATE) { .input_allowed = input_allowed };
    m_Count = count;
    m_Skip = skip;
    m_Menu.suspended = false;
    m_Resumed = false;
}

MENU_EVENTS Menu_Update(const uint16_t keys)
{
    ASSERT(m_Menu.page != MENU_PAGE_NONE);
    MENU_EVENTS events = { .moved_from = -1, .chosen = -1 };
    if (m_Menu.suspended) {
        return events;
    }
    MENU_GATE *const gate = &m_Menu.gates[m_Menu.page];
    events.cancel = (keys & GAME_KEY_CANCEL) != 0;
    if (keys != 0) {
        m_Menu.idle_frame = 0;
    }
    if (m_Resumed) {
        m_Resumed = false;
        gate->drawn = false;
        m_Menu.idle_frame = (uint16_t)(m_Menu.idle_frame + 1u);
        return events;
    }
    if (!gate->drawn) {
        gate->drawn = true;
        m_Menu.idle_frame = 0;
        events.redraw = true;
    }
    const int32_t group = m_Menu.page == MENU_PAGE_MAIN ? 0 : 1;
    const int8_t from = m_Menu.selection;
    if (M_Press(&m_PreviousUp[group], (keys & GAME_KEY_UP) != 0)) {
        M_Move(-1);
    }
    if (M_Press(&m_PreviousDown[group], (keys & GAME_KEY_DOWN) != 0)) {
        M_Move(1);
    }
    const bool left =
        M_Press(&m_PreviousLeft[m_Menu.page], (keys & GAME_KEY_LEFT) != 0);
    const bool right =
        M_Press(&m_PreviousRight[m_Menu.page], (keys & GAME_KEY_RIGHT) != 0);
    if (right && left) {
        events.adjust = MENU_ADJUST_BOTH;
    } else if (right || left) {
        events.adjust = right ? 1 : -1;
    }
    if (!gate->input_allowed) {
        m_Menu.selection = from;
    } else {
        if (m_Menu.selection != from) {
            events.moved_from = from;
        }
        if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
            events.chosen = m_Menu.selection;
        }
    }
    gate->input_allowed = true;
    m_Menu.idle_frame = (uint16_t)(m_Menu.idle_frame + 1u);
    return events;
}

void Menu_Suspend(void)
{
    ASSERT(m_Menu.page != MENU_PAGE_NONE && !m_Menu.suspended);
    m_Menu.suspended = true;
}

void Menu_Resume(void)
{
    ASSERT(m_Menu.suspended);
    m_Menu.suspended = false;
    m_Resumed = true;
}

void Menu_End(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    memset(m_PreviousUp, 0, sizeof(m_PreviousUp));
    memset(m_PreviousDown, 0, sizeof(m_PreviousDown));
    memset(m_PreviousLeft, 0, sizeof(m_PreviousLeft));
    memset(m_PreviousRight, 0, sizeof(m_PreviousRight));
    m_Resumed = false;
}
