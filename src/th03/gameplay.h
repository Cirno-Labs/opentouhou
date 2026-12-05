#pragma once

// Runs a battle and its round retries, resuming at each original wait.

#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/scripts.h"
#include "th03/assets/loaders/sprites.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"

typedef struct {
    PI_IMAGE frame;
    PI_IMAGE shots[18][2];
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

// Loads the battle banks for all eighteen palette selections. The
// allocator keeps all storage, including partial loads.
RESULT Gameplay_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);

// Starts a battle that uses the assets and the session until it ends.
RESULT Gameplay_Begin(
    SESSION *session, const GAMEPLAY_ASSETS *assets, const PI_IMAGE *enemy,
    WAIT_CLOCK *clock);

// Resumes all work up to the next original wait, including update-only
// iterations, and keeps the input it reads. Pushes the pause and holds
// until Gameplay_Resume; requests the winner or, on a quit, the opening.
void Gameplay_Update(void);

// Continues the iteration a pause interrupted, with the last input the
// pause read. A quit finishes that iteration before exit.
void Gameplay_Resume(bool quit, const INPUT_FRAME *input);
void Gameplay_End(void);

// Copies battle counters, RNG, player outcomes and live scores for replay.
void Gameplay_GetView(GAMEPLAY_VIEW *out);
