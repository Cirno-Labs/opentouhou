#pragma once

#include "th10/buttons.h"
#include "th10/menu.h"

#include <stddef.h>
#include <stdint.h>

// Runs th10's boot, its loading screen and the title, with the scenes
// pushed over it, for tests, on a data directory with stand-ins for the
// files that they load.

extern const BUTTONS_SAMPLE g_MenuNoInput;

// Writes the files into a fresh directory named case_name, mounts it,
// starts the game and runs it to the title's opening, which takes input.
void MenuSetup_Start(const char *case_name);

void MenuSetup_Stop(void);

// Writes a copy of size bytes of data as the loose file name at the next
// MenuSetup_Start; name must outlive it.
void MenuSetup_AddFile(const char *name, const void *data, size_t size);

// Runs one tick with input, which must keep the game running.
void MenuSetup_Tick(BUTTONS_SAMPLE input);

// Runs one tick with input, then the replay scan that it asked for, as
// th10/main.c does, and returns whether the game runs on.
bool MenuSetup_TickRunning(BUTTONS_SAMPLE input);

// Runs ticks ticks without input.
void MenuSetup_Run(int32_t ticks);

// Runs a tick with input, then one without input.
void MenuSetup_Press(BUTTONS_SAMPLE input);

// Leaves the opening for the title menu and runs until the menu takes
// input.
void MenuSetup_OpenMenu(void);

// Runs a tick with input, then runs until screen takes input.
void MenuSetup_PressTo(BUTTONS_SAMPLE input, MENU_SCREEN screen);

// Moves the title menu's cursor down to entry and confirms it, then runs
// until the screen that it opens takes input.
void MenuSetup_Choose(int32_t entry);
