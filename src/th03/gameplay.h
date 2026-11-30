#pragma once

// Owns MAIN's battle, round retries and direct update/draw continuations.

#include "th03/assets/battle.h"
#include "th03/assets/stage_intro.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef enum {
    GAMEPLAY_RUNNING,
    GAMEPLAY_QUIT,
    GAMEPLAY_COMPLETE,
} GAMEPLAY_RESULT;

typedef struct {
    uint32_t frame;
    uint16_t result_frame;
    uint32_t random_seed;
    uint32_t random_ring_crc;
    uint8_t random_cursor;
    uint8_t round;
    uint8_t wins[2];
    MATH16_VECTOR centers[2];
    PLAYER_HUD players[2];
    uint32_t scores[2];
} GAMEPLAY_VIEW;

typedef struct {
    GAMEPLAY_RESULT result;
    INPUT_FRAME input;
    bool sensed;
} GAMEPLAY_EVENTS;

// Borrows immutable assets and the resident session for one MAIN lifetime.
RESULT Gameplay_Begin(
    SESSION *session, const STAGE_INTRO_ASSETS *pictures,
    const BATTLE_ASSETS *assets, const PI_IMAGE *enemy, WAIT_CLOCK *clock);

// Resumes all work up to the next original wait, including update-only
// iterations. A pause quit finishes its interrupted iteration before exit.
GAMEPLAY_EVENTS Gameplay_Update(const INPUT_FRAME *input);
void Gameplay_Shutdown(void);

// Copies battle counters, RNG, player outcomes and live scores for replay.
void Gameplay_GetView(GAMEPLAY_VIEW *out);
