#pragma once

#include "th09/scene.h"

// Runs the high score tables of each character, pushed over the title, and
// the code of ten buttons there that opens every character.

extern const SCENE_STRATEGY g_SceneScores;

// Draws a character's rankings, fading in over 30 frames. Difficulty -1
// lights every table; rank -1 highlights no entry.
void Scores_DrawTables(
    int32_t character, int32_t frames, int32_t difficulty, int32_t rank);
