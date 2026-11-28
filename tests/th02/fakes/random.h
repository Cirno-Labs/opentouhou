#pragma once

// A fake th02/random.c: the real ring-consumption logic over the fake's
// own state, so a neighbour test can poke exact ring bytes directly
// instead of reaching through a src view. fake_Rng is test-owned state,
// not a view into src/th02/random.c (which keeps g_Random const outside its
// own module).

#include "th02/random.h"

extern RANDOM_STATE fake_Rng;
