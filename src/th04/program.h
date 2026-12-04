#pragma once

// Runs OP, the first four gameplay stages and MAINE on the resident
// sound/VSync epoch. Preserves pause, dialogue, Continue and recorded-demo
// handoffs. Unsupported later stages stop before their actors start.

#include "shell/game.h"

extern const GAME_DESC g_GameDesc;
