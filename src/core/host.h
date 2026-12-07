#pragma once

// Holds what a game may ask of the program that hosts it: its files and
// patches, the clocks, the devices and bindings, the window mode and the
// saving of its settings. A HOST table answers each ask; the SDL host
// (core/host/sdl.h) runs the games, the null host (core/host/null.h)
// stands in for it in the tests and the replays.

#include "core/host/table.h"
