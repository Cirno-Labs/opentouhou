#pragma once

// Hosts a game in an SDL window: g_SdlHost answers what the game asks of
// its host, and the SDL entry points run it. The parts in core/host/sdl/
// hold its files, settings, input, window and clock; run sets them up,
// ticks the game and draws each display frame.

#include "core/host/sdl/run.h"
