#pragma once

#include "th095/buttons.h"
#include "th095/menu.h"

#include <stdint.h>

// Runs th095's boot and the title, with the scenes pushed over it, for
// tests, on a data directory with stand-ins for the files that they load.

extern const BUTTONS_SAMPLE g_MenuNoInput;

// Writes the files into a fresh directory named case_name, mounts it,
// starts the game with no records and runs it until the title menu takes
// input.
void MenuSetup_Start(const char *case_name);

void MenuSetup_Stop(void);

// Runs one tick with input, which must keep the game running.
void MenuSetup_Tick(BUTTONS_SAMPLE input);

// Runs a tick with input, then one without input.
void MenuSetup_Press(BUTTONS_SAMPLE input);

// Runs a tick with input, then runs until screen takes input.
void MenuSetup_PressTo(BUTTONS_SAMPLE input, MENU_SCREEN screen);

// Moves the title menu's cursor down to entry and confirms it, then runs
// until the screen that it opens takes input.
void MenuSetup_Choose(int32_t entry);
