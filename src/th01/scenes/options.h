#pragma once

// The options pushed over the title's main menu, with the music test as
// their second page.

#include "th01/scene.h"

// The track that the music test shows.
extern const int32_t *const g_MusicTestTrack;

// Resets the music test's track when the opening starts again.
void Options_Init(void);

// Runs over the main menu, sharing its state, and pops itself once the
// wait back to the main menu ends.
extern const SCENE_STRATEGY g_SceneOptions;
