#pragma once

#include "th04/scene.h"

// Plays LOGO and waits for its second measure, or clears Count1 with the
// music off, then runs the fireworks on the process RNG with the original
// sampling points and two-count waits. Marks the logo shown in the
// session and closes after its fade; a failed song load shuts down.
extern const SCENE_STRATEGY g_SceneLogo;
