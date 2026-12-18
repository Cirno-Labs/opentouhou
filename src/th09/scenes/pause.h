#pragma once

#include "th09/scene.h"

// Runs the pause menu over gameplay: resume, quit and its confirmation.
// Owns the seven menu sprites and their selection and closing timers.

// Holds gameplay until the menu resumes or leaves it. Updates at priority
// 1 and draws at 0x22, after the queued ASCII text.
extern const SCENE_STRATEGY g_ScenePause;
