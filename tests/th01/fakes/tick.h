#pragma once

// A fake th01/tick.c for the scene tests: fake_Tick, which g_Tick shows,
// for the test to fill, and calls that log through fake.h, with
// Tick_ClearIntro also clearing fake_Tick.intro_pressed.

#include "th01/tick.h"

extern TICK fake_Tick;
