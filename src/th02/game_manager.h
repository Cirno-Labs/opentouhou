#pragma once

// The play loop: running a stage from entry to its boss, demo playback
// and continues.

#include "th02/assets/loaders/data.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/input.h"
#include "th02/session.h"

#include "core/base/result.h"

typedef enum {
    GAME_MANAGER_RUNNING,
    GAME_MANAGER_CLEAR,
    GAME_MANAGER_GAME_OVER,
    GAME_MANAGER_DEMO_END,
    GAME_MANAGER_ENDING,
} GAME_MANAGER_RESULT;

// A paused frame holds gameplay until GameManager_Resume; keys are the ones
// the pause menu opens with.
typedef struct {
    GAME_MANAGER_RESULT result;
    bool paused;
    uint16_t keys;
} GAME_MANAGER_EVENTS;

// Keeps font, which builds the bomb tail, and clears the slack that a demo
// leaves for the next game.
void GameManager_Init(const FONTS_TRAM_LOADER *font);

// Starts a run; keep session and assets alive until done. high_score is
// the best high score of the difficulty, as stored. Builds the bomb tail
// that the transition reads without the bomb overread fix.
void GameManager_Begin(
    SESSION *session, const GAMEPLAY_ASSETS *assets, const DEMO_RECORD *demo,
    int32_t high_score, bool fix_bomb_transition_overread);

// Begins the next stage, keeping run state, weapon cadence and RNG cursor;
// after a clear, the score delta must be committed.
void GameManager_BeginStage(
    const STAGE_ASSETS *stage, const PATTERN_BANK *patterns,
    const BOMB_ASSETS *bomb);

// Ends the continue screen; session.score is in registration units.
void GameManager_EndCredit(bool resume);

// Runs one frame after Wait_VSync. ENDING follows the final boss's
// dialogue; Extra returns CLEAR and shows its ending after the bonus.
// Stops at a pause request with paused set.
GAME_MANAGER_EVENTS GameManager_Update(const INPUT_SAMPLE *input);

// Continues the frame a pause interrupted with the keys the pause left; a
// quit finishes that frame before the run ends.
// Reports whether the stage waits for the pause menu to close.
bool GameManager_IsPaused(void);

// Returns the result GameManager_Update gives, without running a frame.
GAME_MANAGER_RESULT GameManager_GetResult(void);

void GameManager_Resume(bool quit, uint16_t keys);

// Drops the borrowed session and assets.
void GameManager_End(void);
