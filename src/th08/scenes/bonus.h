#pragma once

#include "th08/scene.h"

// Ends a stage after the interface adds the clear bonus and draws the clear
// screen, over gameplay at calc priority 1: marks it cleared and goes on to
// the next stage, the score entry after practice or Extra, or the ending.

// Goes on to the ending after stage 6A, 6B or 12 steps of the night.
extern const SCENE_STRATEGY g_SceneBonus;
