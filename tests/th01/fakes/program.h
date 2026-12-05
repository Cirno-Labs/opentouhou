#pragma once

// A fake th01/program.c for the scene tests: fake_Assets and fake_Tick,
// which g_Assets and g_Tick show, for the test to fill, and a
// Program_ClearIntro that logs and clears fake_Tick.intro_pressed.

#include "th01/assets/state.h"
#include "th01/program.h"

extern PROGRAM_ASSETS fake_Assets;
extern PROGRAM_TICK fake_Tick;
