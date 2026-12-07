#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/game_over.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/session.h"
#include "th04/wait.h"

typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_CONTINUE,
    GAME_OVER_SCORE,
    GAME_OVER_BAD_ENDING,
} GAME_OVER_RESULT;

// Borrows the suspended MAIN owners, assets, Session, clock and input until
// End. Stage Six returns BAD_ENDING before drawing; Extra skips Continue.
void GameOver_Begin(
    const GAME_OVER_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock,
    INPUT_FRAME *input);

// Drains ready work through the next original wait or route. Saves Continue
// before resetting its resources and score. CONTINUE resumes the same MAIN
// call; SCORE and BAD_ENDING replace MAIN. Retains preceding effects on
// failure and permits only End. The parent services resident audio time.
RESULT GameOver_Update(const INPUT_SAMPLE *sample, GAME_OVER_RESULT *result);

// Drops borrows without erasing text or changing actors, input or clocks.
void GameOver_End(void);

// Runs the continue screen over MAIN on the shared input latch. On a
// continue, closes and resumes gameplay; at stage six, prepares the bad
// ending and opens the fade that ends MAIN; otherwise opens MAINE.
extern const SCENE_STRATEGY g_SceneGameOver;
