#pragma once

// A fake th02/performance.c: the real rating logic over the fake's own
// state, so a neighbour test can set up or assert exact fields directly
// instead of reaching through a src view. fake_Performance is test-owned
// state, not a view into src/th02/performance.c (which keeps
// g_Performance const outside its own module).

#include "th02/performance.h"

extern PERFORMANCE fake_Performance;
