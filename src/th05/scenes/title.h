#pragma once

#include "th05/scene.h"

// Rolls the title in, starts OP outside demos and runs the main menu. After
// 640 idle frames it fades out to the next attract demo, or to the hidden
// Extra demo while Left and Right are held.
extern const SCENE_STRATEGY g_SceneTitle;
