#pragma once

#include "th04/scene.h"

// Plays LOGO and, from its second measure, the fireworks on the process RNG.
// Marks the logo shown in the session and closes after its fade; a failed
// song load shuts down.
extern const SCENE_STRATEGY g_SceneLogo;
