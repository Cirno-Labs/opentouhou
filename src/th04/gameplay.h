#pragma once

#include "th04/assets/fonts.h"
#include "th04/assets/scripts.h"
#include "th04/background.h"
#include "th04/bomb.h"
#include "th04/bosses/boss.h"
#include "th04/hud.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/stage_bonus.h"
#include "th04/transition.h"
#include "th04/wait.h"

#include "core/vfs.h"

typedef struct {
    STAGE_SCRIPT script;
    STAGE_MAP map;
    TILE_IMAGES tiles;
    PATTERN_BANK patterns;
    BOSS_ASSETS boss;
    SPRITE_BANK stars;
} GAMEPLAY_STAGE_ASSETS;

typedef struct {
    const TEXT_FONT *font;
    TEXT_GLYPH gaiji[256];
    GFX_COLOR eye_palette[16];
    SPRITE_BANK eyes[5];
    PATTERN_BANK heroes[2];
    PATTERN_BANK death;
    PATTERN_BANK large_patterns;
    PATTERN_BANK small_patterns;
    BOMB_ASSETS bombs[2];
    HUD_ASSETS hud;
    TRANSITION_ASSETS transition;
    STAGE_BONUS_ASSETS bonus;
    GAMEPLAY_STAGE_ASSETS stages[5];
    TILE_IMAGES marisa_stage_one_tiles;
    DEMO_DATA demos[4];
} GAMEPLAY_ASSETS;

typedef enum {
    GAMEPLAY_RUNNING,
    GAMEPLAY_PAUSE,
    GAMEPLAY_GAME_OVER,
    GAMEPLAY_DIALOGUE_BEFORE_BOSS,
    GAMEPLAY_DIALOGUE_AFTER_BOSS,
    GAMEPLAY_DIALOGUE_BAD_ENDING,
    GAMEPLAY_ENDING,
    GAMEPLAY_RETURN_OPENING,
} GAMEPLAY_EVENT;

typedef struct {
    GAMEPLAY_EVENT event;
    STAGE stage;
    RUN_STATISTICS statistics;
} GAMEPLAY_EVENTS;

// Preloads immutable MAIN resources for both characters and the first
// five stages, all rank-selected eyes and four recorded demo banks.
// Retains raw palette metadata and borrows font until Free. Performs no
// runtime palette import, process initialization or random draws.
// Leaves out empty on failure and releases partial allocations.
RESULT Gameplay_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);
void Gameplay_Free(GAMEPLAY_ASSETS *assets, const ALLOCATOR *allocator);

// Binds fresh MAIN owners and starts resumable source stage setup. Eye
// fades and counted waits run through Update without blocking Begin.
// Borrows assets,
// Session, resident clock and the shared input latch until End.
// Requires Session's actual MAIN process handoff and active application
// audio driver, application Saves, Video and text services. Owns MAIN's
// Audio and Saves processes, Score and the fresh MAIN Wait_Begin point.
// Does not enter MAIN twice or restart these owners on a stage/Continue.
// Fresh resident entry is Stage 1 or Extra; demos start from Stage 1 and
// then select their recorded stage. Stages 2..5 are reached within this
// MAIN lifetime. Current actor admission is Stage 1..5; unsupported later
// stages fail before starting their actors. Later acceptance stays open.
RESULT Gameplay_Begin(
    const GAMEPLAY_ASSETS *assets, SESSION *session, WAIT_CLOCK *clock,
    INPUT_FRAME *input);

// Drains ready work through the next original wait or scene request.
// Samples input only at source requests, preserves whole-frame actor and
// late-draw order, and performs no asset I/O. Scene requests remain pending
// until their matching Resume operation. A failed update retains preceding
// effects and permits only End. Statistics are valid on GAME_OVER and
// RETURN_OPENING and ENDING, before MAIN replacement ends its owners.
RESULT Gameplay_Update(const INPUT_SAMPLE *sample, GAMEPLAY_EVENTS *out);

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
