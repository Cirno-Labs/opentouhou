#pragma once

#include "th05/scene.h"

// Runs MAINE's name entry: the four characters' score lists for the rank,
// the run's score entered into its character's list, and glyph balls that
// carry each chosen glyph from the keyboard to the name while both pages
// flip each frame. Then opens the verdict after the score route; otherwise
// fades the song and returns to OP.
extern const SCENE_STRATEGY g_SceneNameEntry;
