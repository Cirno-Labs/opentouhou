#pragma once

// Runs Music Room input, comments, page flips and polygon motion.

#include "th03/scene.h"

// Resets the selected track and animation when the opening starts again.
void MusicRoom_Init(void);

// Runs the room from the title, keeping the last track and polygon motion
// between visits, then returns to the title.
extern const SCENE_STRATEGY g_SceneMusicRoom;
