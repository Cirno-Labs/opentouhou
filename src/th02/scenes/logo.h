#pragma once

#include "th02/scene.h"

#include <stdint.h>

// Returns the logo's frame, which Program_GetView reports.
int32_t Logo_GetFrame(void);

// Runs the launcher logo until it fades out or a key skips it, then
// switches to the title; its init loads the logo.
extern const SCENE_STRATEGY g_SceneLogo;
