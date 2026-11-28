#pragma once

// A fake th02/display/text.c: the real text-RAM writes and scanout over
// the fake's own state, so a neighbour test can set up or assert exact
// cells directly instead of reaching through a src view. fake_Tram is
// test-owned state, not a view into src/th02/display/text.c (which keeps
// g_Tram const outside its own module).

#include "th02/display/text.h"

extern TRAM fake_Tram;
