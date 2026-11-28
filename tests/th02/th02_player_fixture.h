#pragma once

// g_Player, g_Bomb, g_Shots and g_Miss are read-only outside their owning
// modules; this fixture pulls in each module's private storage so tests
// can poke any field directly for setup and assertions.
#include "th02/bomb/logic.c"
#include "th02/player.c"
#include "th02/shots.c"
