#pragma once

// A fake th02/playfield.c: every entry point logs its call through fake.h
// and stores its fields in fake_Playfield, so a neighbour test can set up
// or assert the pages directly. fake_Playfield is test-owned state, not a
// view into src/th02.

#include "th02/playfield.h"

extern PLAYFIELD_PAGES fake_Playfield;
