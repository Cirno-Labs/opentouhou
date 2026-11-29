#include "th03/screens/main_menu.h"

#include "th03/input.h"

#include "core/base/assert.h"

#include <string.h>

static MAIN_MENU_VIEW m_Menu;

static void M_Move(const int8_t delta)
{
    const int8_t count = m_Menu.kind == MAIN_MENU_MAIN ? 6
        : m_Menu.kind == MAIN_MENU_OPTIONS             ? 4
                                                       : 3;
    m_Menu.selection = (int8_t)((m_Menu.selection + count + delta) % count);
}

static void M_Adjust(
    SESSION *const session, const int8_t delta, const bool music_available,
    MAIN_MENU_EVENTS *const events)
{
    if (m_Menu.selection == 0) {
        session->options.rank = (session->options.rank + 4 + delta) % 4;
    } else if (m_Menu.selection == 1 && music_available) {
        session->options.music = session->options.music == 0 ? 1 : 0;
        events->music_toggles++;
    } else if (m_Menu.selection == 2) {
        session->options.keys = (session->options.keys + 3 + delta) % 3;
    }
}

void MainMenu_Begin(
    const MAIN_MENU_KIND kind, const int8_t selection, const bool input_allowed)
{
    ASSERT(kind >= MAIN_MENU_MAIN && kind <= MAIN_MENU_VERSUS);
    const int8_t count = kind == MAIN_MENU_MAIN ? 6
        : kind == MAIN_MENU_OPTIONS             ? 4
                                                : 3;
    ASSERT(selection >= 0 && selection < count);
    memset(&m_Menu, 0, sizeof(m_Menu));
    m_Menu.kind = kind;
    m_Menu.selection = selection;
    m_Menu.input_allowed = input_allowed;
}

MAIN_MENU_VIEW MainMenu_GetView(void)
{
    return m_Menu;
}

MAIN_MENU_EVENTS MainMenu_Update(
    const uint16_t keys, SESSION *const session, const bool music_available)
{
    MAIN_MENU_EVENTS events = {};
    if (keys == 0) {
        m_Menu.input_allowed = true;
    }
    if (!m_Menu.input_allowed) {
        return events;
    }
    const MAIN_MENU_VIEW before = m_Menu;
    if ((keys & GAME_KEY_UP) != 0) {
        M_Move(-1);
    }
    if ((keys & GAME_KEY_DOWN) != 0) {
        M_Move(1);
    }
    if (m_Menu.kind == MAIN_MENU_OPTIONS) {
        if ((keys & GAME_KEY_RIGHT) != 0) {
            M_Adjust(session, 1, music_available, &events);
            events.changed = true;
        }
        if ((keys & GAME_KEY_LEFT) != 0) {
            M_Adjust(session, -1, music_available, &events);
            events.changed = true;
        }
        if ((keys & GAME_KEY_CANCEL) != 0
            || ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0
                && m_Menu.selection == 3)) {
            m_Menu.kind = MAIN_MENU_MAIN;
            m_Menu.selection = 4;
        }
    } else if (m_Menu.kind == MAIN_MENU_VERSUS) {
        if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
            events.action = MAIN_MENU_VS_START;
        }
    } else {
        if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
            static const MAIN_MENU_ACTION actions[] = {
                MAIN_MENU_STORY,
                MAIN_MENU_VS,
                MAIN_MENU_MUSIC,
                MAIN_MENU_SCORES,
            };
            if (m_Menu.selection < 4) {
                events.action = actions[m_Menu.selection];
            } else if (m_Menu.selection == 4) {
                m_Menu.kind = MAIN_MENU_OPTIONS;
                m_Menu.selection = 0;
            } else {
                events.quit = true;
            }
        }
        if ((keys & GAME_KEY_CANCEL) != 0 && events.action == MAIN_MENU_NONE) {
            events.quit = true;
        }
    }
    events.menu_changed = before.kind != m_Menu.kind;
    events.changed |=
        events.menu_changed || before.selection != m_Menu.selection;
    if (keys != 0) {
        m_Menu.input_allowed = false;
    }
    return events;
}
