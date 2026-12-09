#pragma once

// A fake pc98/zun/random.c: the real generator over state that a test can
// set, so that it can poke exact ring bytes and the cursor.
// src/pc98/zun/random.c keeps g_Random const outside its module.

#include "pc98/zun/random.h"

// Replaces the whole state that g_Random shows.
void FakeRandom_Set(const RANDOM_STATE *state);
