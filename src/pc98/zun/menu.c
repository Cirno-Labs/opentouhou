#include "pc98/zun/menu.h"

#include "core/base/assert.h"

#include <string.h>

static MENU m_Menu;
static const MENU_STRATEGY *m_Strategy;
static int8_t m_Count;
static uint8_t m_Skip;
// Holds confirm from the key that began the menu until it is released. A
// page that follows another one keeps the lock.
static bool m_ConfirmLocked;
// The page leaves the idle frame counting through its keys.
static bool m_KeepIdle;
// The gate that the page's first update sets.
static bool m_Allowed;
static bool m_Resumed;
// The gate and idle frame from before the last update took its keys.
static bool m_UntakenAllowed;
static uint16_t m_UntakenIdle;
// With edge_keys: the keys of the last update, up and down by M_VerticalSlot
// and left and right by page.
static uint16_t m_HeldVertical[MENU_PAGE_COUNT];
static uint16_t m_HeldSide[MENU_PAGE_COUNT];

const MENU *const g_Menu = &m_Menu;

static void M_Move(const int8_t delta)
{
    do {
        m_Menu.selection =
            (int8_t)((m_Menu.selection + m_Count + delta) % m_Count);
    } while ((m_Skip & (1u << m_Menu.selection)) != 0);
}

static void M_Steer(const bool up, const bool down, MENU_EVENTS *const events)
{
    const int8_t from = m_Menu.selection;
    if (up) {
        M_Move(-1);
    }
    if (up && down) {
        events->turned_at = m_Menu.selection;
    }
    if (down) {
        M_Move(1);
    }
    if (m_Menu.selection != from) {
        events->moved_from = from;
    }
}

void Menu_SetStrategy(const MENU_STRATEGY *const strategy)
{
    ASSERT(strategy != nullptr);
    m_Strategy = strategy;
}

void Menu_Begin(
    const MENU_PAGE page, const int8_t count, const int8_t selection,
    const uint8_t skip, const bool input_allowed)
{
    ASSERT(m_Strategy != nullptr);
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
    m_KeepIdle = page == m_Strategy->keep_idle;
    m_Allowed = input_allowed;
    m_Menu.suspended = false;
    m_Resumed = false;
}

static void M_Take(
    MENU_GATE *const gate, const uint16_t keys, MENU_EVENTS *const events)
{
    m_UntakenAllowed = gate->input_allowed;
    m_UntakenIdle = m_Menu.idle_frame;
    events->cancel = (keys & m_Strategy->cancel) != 0;
    if (keys != 0) {
        gate->input_allowed = false;
        if (!m_KeepIdle) {
            m_Menu.idle_frame = 0;
        }
    }
}

// Returns the keys of mask that are down now and were not in the last
// update, and keeps them as the last update's.
static uint16_t M_Pressed(
    uint16_t *const held, const uint16_t keys, const uint16_t mask)
{
    const uint16_t pressed = keys & mask & (uint16_t)~*held;
    *held = keys & mask;
    return pressed;
}

static void M_UpdatePress(
    MENU_GATE *const gate, const uint16_t keys, MENU_EVENTS *const events)
{
    const MENU_STRATEGY *const strategy = m_Strategy;
    const MENU_PAGE page = m_Menu.page;
    const MENU_PAGE slot =
        page == strategy->edge_apart_page ? page : MENU_PAGE_NONE;
    const uint16_t vertical = strategy->up | strategy->down;
    const uint16_t side = strategy->left | strategy->right;
    const uint16_t pressed = M_Pressed(&m_HeldVertical[slot], keys, vertical)
        | M_Pressed(&m_HeldSide[page], keys, side);
    events->cancel = (keys & strategy->cancel) != 0;
    if (keys != 0 && !m_KeepIdle) {
        m_Menu.idle_frame = 0;
    }
    const bool right = (pressed & strategy->right) != 0;
    const bool left = (pressed & strategy->left) != 0;
    if (right && left) {
        events->adjust = MENU_ADJUST_BOTH;
    } else if (right || left) {
        events->adjust = right ? 1 : -1;
    }
    if (gate->input_allowed) {
        M_Steer(
            (pressed & strategy->up) != 0, (pressed & strategy->down) != 0,
            events);
        if ((keys & strategy->confirm) != 0) {
            events->chosen = m_Menu.selection;
        }
    }
    gate->input_allowed = true;
}

MENU_EVENTS Menu_Update(const uint16_t input)
{
    ASSERT(m_Menu.page != MENU_PAGE_NONE);
    MENU_EVENTS events = {
        .moved_from = -1,
        .turned_at = -1,
        .chosen = -1,
    };
    if (m_Menu.suspended) {
        return events;
    }
    MENU_GATE *const gate = &m_Menu.gates[m_Menu.page];
    if (m_Resumed) {
        m_Resumed = false;
        M_Take(gate, input, &events);
        gate->drawn = false;
        m_Menu.idle_frame = (uint16_t)(m_Menu.idle_frame + 1u);
        return events;
    }
    if (!gate->drawn) {
        gate->drawn = true;
        gate->input_allowed = m_Allowed;
        if (!m_KeepIdle) {
            m_Menu.idle_frame = 0;
        }
        events.redraw = true;
    }
    if (m_Strategy->edge_keys) {
        M_UpdatePress(gate, input, &events);
        m_Menu.idle_frame = (uint16_t)(m_Menu.idle_frame + 1u);
        return events;
    }
    const uint16_t confirm = m_Strategy->confirm;
    m_ConfirmLocked &= (input & confirm) != 0;
    const bool locked = m_ConfirmLocked && m_Strategy->lock_confirm != nullptr
        && m_Strategy->lock_confirm();
    const uint16_t keys = locked ? input & ~confirm : input;
    if (keys == 0) {
        gate->input_allowed = true;
    }
    if (gate->input_allowed) {
        M_Steer(
            (keys & m_Strategy->up) != 0, (keys & m_Strategy->down) != 0,
            &events);
        const bool right = (keys & m_Strategy->right) != 0;
        const bool left = (keys & m_Strategy->left) != 0;
        if (right && left) {
            events.adjust = MENU_ADJUST_BOTH;
        } else if (right || left) {
            events.adjust = right ? 1 : -1;
        }
        if ((keys & confirm) != 0) {
            events.chosen = m_Menu.selection;
        }
        M_Take(gate, keys, &events);
    } else {
        m_UntakenAllowed = gate->input_allowed;
        m_UntakenIdle = m_Menu.idle_frame;
    }
    m_Menu.idle_frame = (uint16_t)(m_Menu.idle_frame + 1u);
    return events;
}

void Menu_Suspend(void)
{
    ASSERT(m_Menu.page != MENU_PAGE_NONE && !m_Menu.suspended);
    ASSERT(!m_Strategy->edge_keys);
    m_Menu.gates[m_Menu.page].input_allowed = m_UntakenAllowed;
    m_Menu.idle_frame = m_UntakenIdle;
    m_Menu.suspended = true;
}

void Menu_Resume(void)
{
    ASSERT(m_Menu.suspended);
    m_Menu.suspended = false;
    m_Resumed = true;
    m_Allowed = false;
}

void Menu_End(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    memset(m_HeldVertical, 0, sizeof(m_HeldVertical));
    memset(m_HeldSide, 0, sizeof(m_HeldSide));
    m_Resumed = false;
}
