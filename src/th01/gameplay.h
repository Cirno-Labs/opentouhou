#pragma once

// Runs the stages of a run: stage starts, lives, misses, the victory and
// the fade out before each scene switch; pushes pause, route selection,
// bonus and Game Over over itself. frame.h starts, runs and ends a run,
// life.h runs the lives, stage.h the stage start, and state.h holds the
// state they share. Each part calls only the parts below it.

#include "th01/gameplay/frame.h"
#include "th01/gameplay/life.h"
#include "th01/gameplay/stage.h"
#include "th01/gameplay/state.h"
