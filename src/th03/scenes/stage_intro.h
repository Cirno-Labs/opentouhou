#pragma once

// Shows the round introduction and prepares the hidden battle page.
// Session routing supplies both selected characters before Begin.

#include "th03/assets/loaders/data.h"
#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/pictures.h"
#include "th03/assets/loaders/sprites.h"
#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/scenes/selection.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef struct {
    PI_IMAGE backgrounds[6];
    PI_IMAGE enemies[5];
    SPRITE_BANK numbers;
    FONTS_TEXT titles[9];
    FONTS_TEXT names[9];
} STAGE_INTRO_ASSETS;

// Loads all stage-intro pictures and resolves readable character text.
// Partial allocations remain owned by allocator on failure.
RESULT StageIntro_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    STAGE_INTRO_ASSETS *out);

// Draws the upcoming backdrop on hidden page 1 and keeps page 0 shown.
// Leaves the palette, clock and introduction state unchanged.
void StageIntro_DrawBackground(
    const STAGE_INTRO_ASSETS *assets, const SESSION *session);

// Returns the enemy artwork the last introduction chose.
uint8_t StageIntro_GetEnemy(void);

// Introduces the next round, from a fresh selection, the title's demo or
// a story step, then begins the battle.
extern const SCENE_STRATEGY g_SceneStageIntro;
