#pragma once

// Runs startup, menus, selection, scores and the music room on the resident
// sound/VSync epoch. Stops with an error on unconnected gameplay or demo
// handoffs. Completed OP screens resume the suspended main menu.

#include "shell/game.h"

extern const GAME_DESC g_GameDesc;
