#pragma once

#include "th05/scene.h"

// Rolls the eight title cels in with the tone rising, starts OP outside
// demos, dissolves the background in through the four picture masks, then
// runs the main menu with OP's input and seed call order. Unlike th04's,
// it flips pages after each one-frame wait and puts each cel on two
// frames. Game and Extra open the selection; menu screens that have no
// scene yet close at once. After 640 idle main menu frames it fades out
// and starts the next attract demo, or the hidden Extra demo while Left
// and Right are held.
extern const SCENE_STRATEGY g_SceneTitle;
