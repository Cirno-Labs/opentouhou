#pragma once

// The gameplay loop: running a stage from entry to its boss, pause, demo
// playback and continues.

#include "th02/assets/demos.h"
#include "th02/assets/sprites.h"
#include "th02/audio.h"
#include "th02/bosses/boss.h"

#include "core/base/result.h"

typedef enum {
    GAMEPLAY_RUNNING,
    GAMEPLAY_CLEAR,
    GAMEPLAY_GAME_OVER,
    GAMEPLAY_DEMO_END,
    GAMEPLAY_ENDING,
} GAMEPLAY_RESULT;

typedef struct {
    const MUSIC_WAIT *entry;
    void (*stage)(void *context);
    BOSS_MUSIC bosses;
} GAMEPLAY_MUSIC;

// Starts a run; keep session and assets alive until done. Without the
// bomb overread fix, a complete 72-byte tail is required.
void Gameplay_Begin(
    TH02_SESSION *session, const GAMEPLAY_ASSETS *assets,
    const GAMEPLAY_MUSIC *music, const DEMO_RECORD *demo,
    int32_t highest_record, bool fix_bomb_transition_overread,
    const uint8_t *bomb_transition_tail);

// Begins the next stage, keeping run state, weapon cadence and RNG cursor;
// after a clear, the score delta must be committed.
void Gameplay_BeginStage(
    const STAGE_ASSETS *stage, const PATTERN_BANK *patterns,
    const BOMB_ASSETS *bomb);

// Ends the continue screen; session.score is in registration units.
void Gameplay_EndCredit(bool resume);

// Runs one frame after Wait_VSync. ENDING follows the final boss's
// dialogue; Extra returns CLEAR and shows its ending after the bonus.
GAMEPLAY_RESULT Gameplay_Update(const TH02_INPUT *input);

// Drops the borrowed session and assets.
void Gameplay_Shutdown(void);

// Frees the gameplay working set's slots 128 and up and reloads patterns,
// mirroring retail's stage-local pattern bank; a no-op outside a run.
void Gameplay_SelectPatterns(const PATTERN_BANK *patterns);

// Copies the other page through the working set's 32000 scratch bytes;
// fails, changing nothing, when they are not free.
RESULT Gameplay_CopyPage(uint8_t destination);
