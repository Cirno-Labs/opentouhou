#include "th03/menu.h"

#include "th03/input.h"
#include "th03/session.h"

#include "core/base/assert.h"

static MENU m_Menu;
static int8_t m_Count;
static uint8_t m_Skip;
// Holds confirm from the key that began the menu until it is released. A
// page that follows another one keeps the lock.
static bool m_ConfirmLocked;

const MENU *const g_Menu = &m_Menu;

static void M_Move(const int8_t delta)
{
    do {
        m_Menu.selection =
            (int8_t)((m_Menu.selection + m_Count + delta) % m_Count);
    } while ((m_Skip & (1u << m_Menu.selection)) != 0);
}

void Menu_Begin(
    const MENU_PAGE page, const int8_t count, const int8_t selection,
    const uint8_t skip, const bool input_allowed)
{
    ASSERT(page > MENU_PAGE_NONE && page < MENU_PAGE_COUNT);
    ASSERT(count > 0 && count <= 8);
    ASSERT(selection >= 0 && selection < count);
    if (m_Menu.page == MENU_PAGE_NONE) {
        m_ConfirmLocked = true;
    }
    m_Menu.page = page;
    m_Menu.selection = selection;
    m_Menu.gates[page] = (MENU_GATE) { .input_allowed = input_allowed };
    m_Count = count;
    m_Skip = skip;
}

MENU_EVENTS Menu_Update(const uint16_t input)
{
    ASSERT(m_Menu.page != MENU_PAGE_NONE);
    MENU_EVENTS events = { .moved_from = -1, .chosen = -1 };
    MENU_GATE *const gate = &m_Menu.gates[m_Menu.page];
    if (!gate->drawn) {
        gate->drawn = true;
        m_Menu.idle_frame = 0;
        events.redraw = true;
    }
    const uint16_t confirm = GAME_KEY_OK | GAME_KEY_SHOT;
    m_ConfirmLocked &= (input & confirm) != 0;
    const uint16_t keys = g_Session->options.fix_debouncing && m_ConfirmLocked
        ? input & ~confirm
        : input;
    if (keys == 0) {
        gate->input_allowed = true;
    }
    if (gate->input_allowed) {
        const int8_t from = m_Menu.selection;
        if ((keys & GAME_KEY_UP) != 0) {
            M_Move(-1);
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            M_Move(1);
        }
        if (m_Menu.selection != from) {
            events.moved_from = from;
        }
        const bool right = (keys & GAME_KEY_RIGHT) != 0;
        const bool left = (keys & GAME_KEY_LEFT) != 0;
        if (right && left) {
            events.adjust = MENU_ADJUST_BOTH;
        } else if (right || left) {
            events.adjust = right ? 1 : -1;
        }
        if ((keys & confirm) != 0) {
            events.chosen = m_Menu.selection;
        }
        events.cancel = (keys & GAME_KEY_CANCEL) != 0;
        if (keys != 0) {
            gate->input_allowed = false;
            m_Menu.idle_frame = 0;
        }
    }
    m_Menu.idle_frame = (uint16_t)(m_Menu.idle_frame + 1u);
    return events;
}

void Menu_End(void)
{
    m_Menu.page = MENU_PAGE_NONE;
}
