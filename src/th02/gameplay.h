#pragma once

// The play loop: running a stage from entry to its boss, demo playback
// and continues.

#include "th02/assets/loaders/data.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/input.h"
#include "th02/session.h"

#include "core/base/result.h"

typedef enum {
    GAMEPLAY_RUNNING,
    GAMEPLAY_CLEAR,
    GAMEPLAY_GAME_OVER,
    GAMEPLAY_DEMO_END,
    GAMEPLAY_ENDING,
} GAMEPLAY_RESULT;

// A paused frame holds gameplay until Gameplay_Resume; keys are the ones
// the pause menu opens with.
typedef struct {
    GAMEPLAY_RESULT result;
    bool paused;
    uint16_t keys;
} GAMEPLAY_EVENTS;

// Keeps text RAM's ANK 0x56, which builds the bomb tail, and clears the
// slack that a demo leaves for the next game.
void Gameplay_Init(const TEXT_GLYPH *bomb_glyph);

// Starts a run; keep the assets alive until done. high_score is the best
// high score of the difficulty, as stored. Builds the bomb tail that the
// transition reads without the bomb overread fix.
void Gameplay_Begin(
    const GAMEPLAY_ASSETS *assets, const DEMO_RECORD *demo, int32_t high_score,
    bool fix_bomb_transition_overread);

// Begins the next stage, keeping run state, weapon cadence and RNG cursor;
// after a clear, the score delta must be committed.
void Gameplay_BeginStage(
    const STAGE_ASSETS *stage, const PATTERN_BANK *patterns,
    const BOMB_ASSETS *bomb);

// Ends the continue screen; session.score is in registration units.
void Gameplay_EndCredit(bool resume);

// Runs one frame after Wait_VSync. ENDING follows the final boss's
// dialogue; Extra returns CLEAR and shows its ending after the bonus.
// Stops at a pause request with paused set.
GAMEPLAY_EVENTS Gameplay_Update(const INPUT_SAMPLE *input);

// Returns the result Gameplay_Update gives, without running a frame.
GAMEPLAY_RESULT Gameplay_GetResult(void);

// Continues the frame a pause interrupted with the keys the pause left; a
// quit finishes that frame before the run ends.
void Gameplay_Resume(bool quit, uint16_t keys);

// Drops the borrowed session and assets.
void Gameplay_End(void);
