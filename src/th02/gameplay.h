#pragma once

// The play loop: running a stage from entry to its boss, demo playback
// and continues.

#include "th02/assets/loaders/data.h"
#include "th02/assets/loaders/gameplay.h"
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

// Holds gameplay until Gameplay_Resume; keys are what the pause menu opens
// with.
typedef struct {
    GAMEPLAY_RESULT result;
    bool paused;
    uint16_t keys;
} GAMEPLAY_EVENTS;

// Keeps text RAM's ANK 0x56, which builds the bomb tail, and clears the
// slack that a demo leaves for the next game.
void Gameplay_Init(const TEXT_GLYPH *bomb_glyph);

// Starts a run; keep the assets alive until done. high_score is the
// difficulty's stored best. Builds the bomb tail the transition reads.
void Gameplay_Begin(
    const GAMEPLAY_ASSETS *assets, const DEMO_RECORD *demo, int32_t high_score,
    bool fix_bomb_transition_overread);

// Begins the next stage, keeping run state, weapon cadence and RNG cursor;
// after a clear, the score delta must be committed.
void Gameplay_BeginStage(
    const STAGE_ASSETS *stage, const PATTERN_BANK *patterns,
    const BOMB_ASSETS *bomb);

// Ends the continue screen; session.score is in name entry units.
void Gameplay_EndCredit(bool resume);

// Runs one frame after Wait_VSync. Extra returns CLEAR and shows its ending
// after the bonus. Stops at a pause request with paused set.
GAMEPLAY_EVENTS Gameplay_Update(const INPUT_SAMPLE *input);

// Returns the result Gameplay_Update gives, without running a frame.
GAMEPLAY_RESULT Gameplay_GetResult(void);

// Continues a paused frame with the pause's keys; a quit finishes that frame.
void Gameplay_Resume(bool quit, uint16_t keys);

// Drops the borrowed session and assets.
void Gameplay_End(void);
