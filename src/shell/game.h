#pragma once

// Hosts a game inside the shell: run drives it through the SDL entry
// points, and the other parts hold its files, settings, input, window and
// clock, which the game reads and changes from a tick.

#include "shell/game/clock.h"
#include "shell/game/files.h"
#include "shell/game/input.h"
#include "shell/game/run.h"
#include "shell/game/settings.h"
#include "shell/game/window.h"
