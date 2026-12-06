#pragma once

// Clears both scores, offers remaining credits and shows Game Over on exit.
// A nonzero-credit choice restores lives and steps back the advanced stage.

#include "th03/scene.h"

// Offers a continue after a lost story: resumes the stage or returns to
// the opening.
extern const SCENE_STRATEGY g_SceneGameOver;
