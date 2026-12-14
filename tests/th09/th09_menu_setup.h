#pragma once

#include "tests/th09/th09_data.h"
#include "th09/buttons.h"

#include <stdint.h>

// Runs th09's title and the scenes pushed over it for tests, on a data
// directory with stand-ins for the title's files.

// Counts the tunes of the music room's sprt/musiccmt.txt.
#define MENU_SETUP_TUNE_COUNT 12

extern const BUTTONS_SAMPLE g_MenuNoInput;

// Writes the title's files into a fresh directory named case_name, mounts
// it, resets the game state and registers the scenes.
void MenuSetup_Start(const char *case_name);

// Writes data as the loose file name of the directory.
void MenuSetup_WriteFile(const char *name, const void *data, size_t size);

// Writes the MSG file name in the setup's directory, over the one that
// MenuSetup_Start wrote.
void MenuSetup_WriteMsg(
    const char *name, const TH09_DATA_MSG_SCRIPT *scripts, int32_t count);

// Mounts the directory again, so that the files written since the last
// mount are found.
void MenuSetup_Remount(void);

void MenuSetup_Stop(void);

// Runs one tick with P1's and P2's samples.
void MenuSetup_Tick2(BUTTONS_SAMPLE p1, BUTTONS_SAMPLE p2);

// Runs one tick with P1's sample.
void MenuSetup_Tick(BUTTONS_SAMPLE input);

// Runs ticks ticks without input.
void MenuSetup_Run(int32_t ticks);

// Runs a tick with P1's sample, then one without input.
void MenuSetup_Press(BUTTONS_SAMPLE input);

// Runs a tick with side's sample, then one without input.
void MenuSetup_PressOn(SIDE_ID side, BUTTONS_SAMPLE input);
