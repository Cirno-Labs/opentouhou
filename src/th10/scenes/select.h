#pragma once

#include "th10/scene.h"

// Runs the difficulty, character, shot type and practice stage selects,
// pushed over the title, and starts the game they choose.

// Runs the selects at calc priority 6 and draws the practice stages' rows
// at draw priority 3. Each select opens the next on confirm and the one
// before on cancel; leaving the difficulty select returns to the title
// menu. Extra offers only the shot types that cleared the game, and
// practice only the stages open to the shot type, as th10/progress.h
// records them. The stage starts 40 calcs after the last confirm.
//
// The original's practice select also takes the lives to start with from
// the digit keys 1 to 9 held at the confirm. The port keeps the default.
extern const SCENE_STRATEGY g_SceneSelect;
