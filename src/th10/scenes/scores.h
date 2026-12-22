#pragma once

#include "th10/scene.h"

// Runs the player data screen, pushed over the title: the high scores of
// each shot and difficulty, the play counts and the spell card record.

// Runs the screen at calc priority 6 and draws its rows at draw priority
// 3. Left and right pick the shot, up and down the difficulty, confirm
// steps through the pages, the high scores and then ten spell cards a
// page, and cancel returns to the title menu. A spell card page names the
// cards met on any shot and counts the captures and attempts of the shot
// picked. The keyboard sequence that opens every stage is not ported.
extern const SCENE_STRATEGY g_SceneScores;
