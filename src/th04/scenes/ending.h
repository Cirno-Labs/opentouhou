#pragma once

// The start of MAINE and the wait before its score registration.

#include "th04/scene.h"

// Replaces MAIN with MAINE: ends gameplay and dialogue, clears input,
// VRAM and text, starts the ending's audio and saves, then opens the
// registration delay or the cutscene that the end sequence asks for.
extern const SCENE_STRATEGY g_SceneMaine;

// Waits 100 counts, then opens score registration.
extern const SCENE_STRATEGY g_SceneRegistrationDelay;
