#pragma once

// A fake th01/player/character.c for the tests of its neighbours:
// fake_Player, which g_Player shows, for the test to fill. Each call is
// logged; the setters change fake_Player as the real ones change the
// player, and the updates do nothing but log.

#include "th01/player/character.h"

extern PLAYER fake_Player;
