#pragma once

// A fake th01/stage.c (with its obstacles and Orb composite) for the
// tests of the modules that read the stage: fake_Stage, which g_Stage
// shows, for the test to fill. Each call is logged; Init, BeginRun,
// Enter, BreakCombo and AddScore change fake_Stage as the real ones
// change the stage, the rest only log.

#include "th01/stage.h"

extern STAGE_STATE fake_Stage;
