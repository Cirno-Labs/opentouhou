#pragma once

#include "th05/scene.h"

// Plays LOGO and waits for its second measure, or clears Count1 with the
// music off, then runs the fireworks on the process RNG with the original
// sampling points and two-count waits. Unlike th04's, it senses the keys
// at the start of each frame. Marks the logo shown in the session and
// closes after its fade.
extern const SCENE_STRATEGY g_SceneLogo;
