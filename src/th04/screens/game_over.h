#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

typedef struct {
    FONTS_TEXT erase;
} GAME_OVER_ASSETS;

typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_CONTINUE,
    GAME_OVER_SCORE,
    GAME_OVER_BAD_ENDING,
} GAME_OVER_RESULT;

RESULT GameOver_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, GAME_OVER_ASSETS *out);
void GameOver_Free(GAME_OVER_ASSETS *assets, const ALLOCATOR *allocator);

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
