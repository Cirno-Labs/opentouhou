#pragma once

// The start of MAINE, the wait before its score registration, and the
// way back from MAIN or MAINE to OP.

#include "th04/scene.h"

// Replaces MAIN with MAINE: ends gameplay and dialogue, hands the run's
// statistics to the session, clears input, VRAM and text, starts the
// ending's audio and saves, then opens the registration delay or the
// cutscene that the end sequence asks for.
extern const SCENE_STRATEGY g_SceneMaine;

// Waits 100 counts, then opens score registration.
extern const SCENE_STRATEGY g_SceneRegistrationDelay;

// Ends MAIN and keeps its run, or ends MAINE's audio and saves processes,
// whichever runs, for a return to OP. Then clears VRAM, and text unless
// from gameplay, resets the palette and restarts the clock.
void Ending_ReturnToOpening(SCENE from);

// Ends MAINE's audio and saves processes; does nothing when they do not
// run.
void Ending_End(void);
