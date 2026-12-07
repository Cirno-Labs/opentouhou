#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/gameplay.h"
#include "th04/assets/loaders/scripts.h"
#include "th04/background.h"
#include "th04/bomb.h"
#include "th04/bosses/boss.h"
#include "th04/hud.h"
#include "th04/input.h"
#include "th04/player.h"
#include "th04/score.h"
#include "th04/session.h"
#include "th04/stage_bonus.h"
#include "th04/transition.h"
#include "th04/wait.h"

#include "core/vfs.h"

typedef struct {
    bool active;
    bool actors_active;
    uint16_t frame;
    uint16_t std_frames;
    uint32_t total_frames;
    uint32_t slow_frames;
    uint8_t rank;
    uint8_t slowdown;
    bool scroll_active;
    PLAYER player;
    SCORE score;
    SHOT_POWER shot_power;
    uint8_t boss_phase;
    bool midboss_active;
    bool bomb_active;
} GAMEPLAY_VIEW;

// Binds fresh MAIN owners and starts resumable source stage setup. Eye
// fades and counted waits run through Update without blocking Begin.
// Borrows assets,
// Session, resident clock and the shared input latch until End.
// Requires Session's actual MAIN process handoff and active application
// audio driver, application Saves, Video and text services. Owns MAIN's
// Audio and Saves processes, Score and the fresh MAIN Wait_Begin point.
// Does not enter MAIN twice or restart these owners on a stage/Continue.
// Fresh resident entry is Stage 1 or Extra; demos start from Stage 1 and
// then select their recorded stage. Stages 2..6 are reached within this
// MAIN lifetime. Extra starts its own MAIN process and runs both sisters.
RESULT Gameplay_Begin(
    const GAMEPLAY_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock,
    INPUT_FRAME *input);

// Drains ready work through the next original wait or scene request.
// Samples input only at source requests, preserves whole-frame actor and
// late-draw order, and performs no asset I/O. Pushes suspended calls and
// requests process replacements through the scene stack. A failed update
// retains preceding effects and permits only End.
RESULT Gameplay_Update(const INPUT_SAMPLE *sample);

// Copies the current run's statistics before MAIN ends.
void Gameplay_GetStatistics(RUN_STATISTICS *out);

// Resumes after Pause using the shared latch left by that screen. Quit
// finishes the suspended iteration before emitting RETURN_OPENING.
void Gameplay_ResumePause(bool quit);

// Resumes only an accepted Continue that returns to the same MAIN call,
// after its real owners have reset resources, score, power and HUD.
// Successful replacement ends MAIN and must never call this operation.
void Gameplay_ResumeGameOver(void);

// Resumes after the real dialogue returns. Pre-boss return activates
// selected dispatch and title at the original call point. Post-boss return
// continues the same Boss call and awards its returned defeated fact.
// Installs the source two-pass full-tile normal background; pre-boss
// activation immediately replaces it. Bomb background calls consume no pass.
// Bad-ending dialogue publishes ENDING without resuming the boss or actors.
void Gameplay_ResumeDialogue(void);

// Changes the shared stage bindings at suspended scene points. Clear retains
// the common first 128 images. Append retains its quiet palette import and
// reports invalid geometry or capacity before changing bindings.
void Gameplay_ClearStagePatterns(void);
RESULT Gameplay_AppendPatterns(const PATTERN_BANK *bank);

// Borrows the stable read-only 256-slot MAIN table until End. Script-loaded
// banks must remain alive until Gameplay_End, including after Dialogue_End.
const PATTERN_IMAGE *Gameplay_GetPatterns(void);

// Drops all actor and source borrows before assets/font/arena release.
// Ends owned MAIN Audio/Saves/Score state without changing Session's
// program or ending the resident audio driver. Discards pending score delta.
// Disables the owned MAIN IRQ without clearing its clock storage or epoch.
void Gameplay_End(void);

// Copies live MAIN state for replay; clears inactive portions.
void Gameplay_GetView(GAMEPLAY_VIEW *out);
