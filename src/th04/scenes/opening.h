#pragma once

#include "th04/assets/loaders/opening.h"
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
// original input requests. Suspends foreign calls before the menu suffix.
// Replaces OP with a demo without a suffix; quits after its last wait.
// Requires End after failure. Loads no assets; score recreation may write
// the user score file through Saves.
RESULT Opening_Update(const INPUT_SAMPLE *sample);

// Resumes GAME, EXTRA, SCORES or MUSIC on the next Update at the same time.
// Uses the shared latch left by that screen, without another reset/sample.
void Opening_Return(void);

// Ends owned processes and text bindings before the parent releases assets.
// Leaves session program changes to the parent.
void Opening_End(void);
