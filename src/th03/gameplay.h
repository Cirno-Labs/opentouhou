#pragma once

// Runs a battle and its round retries, resuming at each original wait.

#include "th03/assets/loaders/gameplay.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "pc98/zun/pi.h"

// Holds the counters of the battle that runs.
typedef struct {
    uint32_t frame;
    uint16_t result_frame;
    uint8_t round;
    uint8_t wins[2];
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Starts a battle that uses the assets and the session until it ends.
RESULT Gameplay_Begin(const GAMEPLAY_ASSETS *assets, const PI_IMAGE *enemy);

// Resumes all work up to the next original wait, including update-only
// iterations, and keeps the input it reads. Pushes the pause and holds
// until Gameplay_Resume; requests the winner or, on a quit, the opening.
void Gameplay_Update(void);

// Continues the iteration a pause interrupted, with the last input the
// pause read. A quit finishes that iteration before exit.
void Gameplay_Resume(bool quit, const INPUT_FRAME *input);
void Gameplay_End(void);
