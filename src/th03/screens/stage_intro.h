#pragma once

// Shows the round introduction and prepares the hidden battle page.
// Session routing supplies both selected characters before Begin.

#include "th03/assets/data.h"
#include "th03/assets/fonts.h"
#include "th03/assets/pictures.h"
#include "th03/assets/sprites.h"
#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/screens/selection.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef struct {
    PI_IMAGE backgrounds[6];
    PI_IMAGE enemies[5];
    SPRITE_BANK numbers;
    FONTS_TEXT titles[9];
    FONTS_TEXT names[9];
} STAGE_INTRO_ASSETS;

typedef struct {
    MUSIC_ID music;
    uint8_t enemy;
    bool load_music;
    bool clear_single;
    bool sensed;
    bool complete;
} STAGE_INTRO_EVENTS;

// Loads all stage-intro pictures and resolves readable character text.
// Partial allocations remain owned by allocator on failure.
RESULT StageIntro_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    STAGE_INTRO_ASSETS *out);

// Draws the upcoming backdrop on hidden page 1 and keeps page 0 shown.
// Leaves the palette, clock and introduction state unchanged.
void StageIntro_DrawBackground(
    const STAGE_INTRO_ASSETS *assets, const SESSION *session);

void StageIntro_Begin(
    const STAGE_INTRO_ASSETS *assets, const GAMEPLAY_ASSETS *battle,
    const SELECTION_ASSETS *portraits, const SESSION *session,
    WAIT_CLOCK *clock);

// Returns the enemy artwork index with completion.
STAGE_INTRO_EVENTS StageIntro_Update(const INPUT_FRAME *input);
