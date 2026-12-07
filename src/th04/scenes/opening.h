#pragma once

#include "th04/assets/loaders/opening.h"
#include "th04/scene.h"
#include "th04/scenes/logo.h"
#include "th04/scenes/main_menu.h"
#include "th04/scenes/setup.h"
#include "th04/scenes/title.h"

// Starts OP's score process and text binding. Starts sound after setup.
// Borrows assets, session, clock and the shared input latch until End.
// Requires initialized application audio, scores, video and text RAM.
RESULT Opening_Begin(
    const OPENING_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock,
    INPUT_FRAME *input);

// Drains ready work at the last serviced sound/VSync time. Samples only at
// original input requests. Holds while a scene is pushed over it, and
// resumes the menu on the shared latch that scene left, without another
// reset or sample.
// Replaces OP with a demo without a suffix; quits after its last wait.
// Requires End after failure. Loads no assets; score recreation may write
// the user score file through Saves.
RESULT Opening_Update(const INPUT_SAMPLE *sample);

// Ends owned processes and text bindings before the parent releases assets.
// Leaves session program changes to the parent.
void Opening_End(void);

// Begins OP on a fresh input latch, after the return from MAIN or MAINE
// when there was one, with the music room's process. Fades the song when
// it ends for a game, not a demo.
extern const SCENE_STRATEGY g_SceneOpening;
