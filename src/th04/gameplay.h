#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/gameplay.h"
#include "th04/assets/loaders/scripts.h"
#include "th04/background.h"
#include "th04/bomb.h"
#include "th04/boss.h"
#include "th04/hud.h"
#include "th04/input.h"
#include "th04/player.h"
#include "th04/score.h"
#include "th04/session.h"
#include "th04/stage_bonus.h"
#include "th04/transition.h"
#include "th04/wait.h"

#include "core/vfs.h"

// Holds the counters of the MAIN run that runs; zero outside it.
typedef struct {
    uint32_t total_frames;
    uint32_t slow_frames;
    uint16_t std_frames;
    uint16_t frame;
    uint8_t rank;
    uint8_t slowdown;
    bool scroll_active;
    bool begun;
    bool actors_started;
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Binds fresh MAIN owners and starts the stage setup, which Update
// resumes. Borrows assets until End. Requires Session's MAIN process
// handoff, the program clock and the audio driver, as well as HighScores,
// Video and text services. Owns MAIN's Audio and HighScores processes and
// Score.
RESULT Gameplay_Begin(const GAMEPLAY_ASSETS *assets);

// Drains ready work through the next wait or scene request, without asset
// I/O. A failed update keeps earlier effects and permits only End.
RESULT Gameplay_Update(const INPUT_SAMPLE *sample);

// Copies the current run's statistics before MAIN ends.
void Gameplay_GetStatistics(RUN_STATISTICS *out);

// Resumes after Pause using the shared latch left by that screen.
void Gameplay_ResumePause(bool quit);

// Resumes only an accepted Continue that returns to the same MAIN call,
// after its real owners have reset resources, score, power and HUD.
// Successful replacement ends MAIN and must never call this operation.
void Gameplay_ResumeGameOver(void);

// Resumes after the dialogue returns: before a boss it starts the boss,
// after one it continues the Boss call and awards its defeat. A
// bad-ending dialogue publishes ENDING without resuming the boss or
// actors.
void Gameplay_ResumeDialogue(void);

// Changes the shared stage bindings at suspended scene points. Clear
// retains the common first 128 images.
void Gameplay_ClearStagePatterns(void);
RESULT Gameplay_AppendPatterns(const BFNT_PATTERN_BANK *bank);

// Borrows the stable read-only 256-slot MAIN table until End. Script-loaded
// banks must remain alive until Gameplay_End, including after Dialogue_End.
const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void);

// Drops all actor and source borrows before assets/font/arena release.
// Ends owned MAIN Audio/HighScores/Score state without changing Session's
// program or ending the resident audio driver. Discards pending score delta.
// Disables the owned MAIN IRQ without clearing its clock storage or epoch.
void Gameplay_End(void);
