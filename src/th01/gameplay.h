#pragma once

// Runs the stages of a run: stage starts, lives, misses, the victory and
// the fade out before each scene switch; pushes pause, route selection,
// bonus and Game Over over itself. gameplay.h starts, runs and ends a
// run, life.h runs the lives and stage.h the stage start.

#include "th01/gameplay/gameplay.h"
#include "th01/gameplay/life.h"
#include "th01/gameplay/stage.h"
