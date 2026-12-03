#include "th02/screens/menu.h"

#include "th02/settings.h"

#include "core/base/assert.h"

static const char *const m_Ranks[] = {
    "  EASY ",
    " NORMAL",
    "  HARD ",
    "LUNATIC",
};

void Menu_Move(
    MENU_NAV *const nav, const int8_t maximum, const int8_t direction)
{
    ASSERT(maximum >= 0 && (direction == -1 || direction == 1));
    nav->selection = (int8_t)(nav->selection + direction);
    if (!nav->in_option && !nav->extra_unlocked && nav->selection == 1) {
        nav->selection = (int8_t)(nav->selection + direction);
    }
    if (nav->selection < 0) {
        nav->selection = maximum;
    }
    if (nav->selection > maximum) {
        nav->selection = 0;
    }
}

void Menu_Clear(TRAM_CONSOLE *const console, const uint8_t clear_attribute)
{
    if (console != nullptr) {
        Text_ConsoleClear(console);
    } else {
        Text_Fill(' ', clear_attribute);
    }
}

const char *Menu_GetDifficultyName(const int8_t difficulty)
{
    ASSERT(difficulty >= DIFFICULTY_EASY && difficulty <= DIFFICULTY_LUNATIC);
    return m_Ranks[difficulty];
}
