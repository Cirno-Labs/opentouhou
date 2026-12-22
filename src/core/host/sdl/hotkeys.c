#include "core/host/sdl/hotkeys.h"

static const INPUT_ACTION m_Actions[] = {
    INPUT_BUTTON(
        SDL_HOST_HOTKEYS, screenshot, "print_screen, f12", nullptr, nullptr),
    INPUT_BUTTON(
        SDL_HOST_HOTKEYS, fullscreen, "f11, alt+return", nullptr, nullptr),
    INPUT_BUTTON(SDL_HOST_HOTKEYS, scaling, "f3", nullptr, nullptr),
    INPUT_BUTTON(SDL_HOST_HOTKEYS, interpolation, "f4", nullptr, nullptr),
};

const INPUT_SCHEMA g_SdlHostHotkeysSchema = {
    .actions = m_Actions,
    .count = ARRAY_SIZE(m_Actions),
    .size = sizeof(SDL_HOST_HOTKEYS),
    .players = 1,
};
