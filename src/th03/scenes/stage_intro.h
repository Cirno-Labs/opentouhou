#pragma once

// Shows the round introduction and prepares the hidden battle page.
// Session routing supplies both selected characters before Begin.

#include "th03/assets/loaders/stage_intro.h"
#include "th03/scene.h"
#include "th03/session.h"

// Draws the upcoming backdrop on hidden page 1 and keeps page 0 shown.
// Leaves the palette, clock and introduction state unchanged.
void StageIntro_DrawBackground(
    const STAGE_INTRO_ASSETS *assets, const SESSION *session);

// Returns the enemy artwork the last introduction chose.
uint8_t StageIntro_GetEnemy(void);

// Introduces the next round, from a fresh character select, the title's demo or
// a story step, then begins the battle.
extern const SCENE_STRATEGY g_SceneStageIntro;
