#pragma once

// Owns MAIN's battle, round retries and direct update/draw continuations.

#include "th03/assets/fonts.h"
#include "th03/assets/scripts.h"
#include "th03/assets/sprites.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/screens/stage_intro.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"

typedef struct {
    BFNT players[18];
    SPRITE_BANK bombs[18];
    SPRITE_BANK portraits[18];
    BFNT loss;
    BFNT round;
    BFNT rings;
    TEXT_GLYPH gaiji[256];
    FORMATIONS formations;
    FONTS_TEXT results[9];
} GAMEPLAY_ASSETS;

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
    bool paused;
} GAMEPLAY_EVENTS;

// Loads the battle banks for all eighteen palette selections. The
// allocator owns all storage, including partial loads.
RESULT Gameplay_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);

// Borrows immutable assets and the resident session for one MAIN lifetime.
RESULT Gameplay_Begin(
    SESSION *session, const STAGE_INTRO_ASSETS *pictures,
    const GAMEPLAY_ASSETS *assets, const PI_IMAGE *enemy, WAIT_CLOCK *clock);

// Resumes all work up to the next original wait, including update-only
// iterations. Stops at a pause request with `paused` set and holds until
// Gameplay_Resume.
GAMEPLAY_EVENTS Gameplay_Update(const INPUT_FRAME *input);

// Continues the iteration a pause interrupted, with the last input the
// pause read. A quit finishes that iteration before exit.
void Gameplay_Resume(bool quit, const INPUT_FRAME *input);
void Gameplay_Shutdown(void);

// Copies battle counters, RNG, player outcomes and live scores for replay.
void Gameplay_GetView(GAMEPLAY_VIEW *out);
