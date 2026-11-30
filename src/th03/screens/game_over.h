#pragma once

// Clears both scores, offers remaining credits and shows Game Over on exit.
// A nonzero-credit choice restores lives and steps back the advanced stage.

#include "th03/assets/game_over.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_RESUME,
    GAME_OVER_EXIT,
} GAME_OVER_RESULT;

typedef struct {
    bool sensed;
    GAME_OVER_RESULT result;
} GAME_OVER_EVENTS;

void GameOver_Begin(
    const GAME_OVER_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock);
GAME_OVER_EVENTS GameOver_Update(const INPUT_FRAME *input);
