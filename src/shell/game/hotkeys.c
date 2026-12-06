#include "shell/game/hotkeys.h"

static const INPUT_ACTION m_Actions[] = {
    INPUT_BUTTON(
        SHELL_HOTKEYS, screenshot, "print_screen, f12", nullptr, nullptr),
    INPUT_BUTTON(
        SHELL_HOTKEYS, fullscreen, "f11, alt+return", nullptr, nullptr),
};

const INPUT_SCHEMA g_ShellHotkeysSchema = {
    .actions = m_Actions,
    .count = ARRAY_SIZE(m_Actions),
    .size = sizeof(SHELL_HOTKEYS),
    .players = 1,
};
