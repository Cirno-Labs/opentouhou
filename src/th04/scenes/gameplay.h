#pragma once

// MAIN's gameplay and the fade that ends it.

#include "th04/scene.h"

// Begins MAIN on a fresh input latch: the session's demo, Extra or normal
// run, then gameplay and its dialogue. Ends them for OP or MAINE and hands
// the run's statistics to the session.
extern const SCENE_STRATEGY g_SceneGameplay;

// Fades the song and the palette out over MAIN's last frame, then opens
// MAINE.
extern const SCENE_STRATEGY g_SceneMainEndFade;
