#pragma once

// A fake th02/score.c: the real scoring logic over the fake's own state,
// so a neighbour test can set up or assert exact score fields directly
// instead of reaching through a src view. fake_Score is test-owned
// state, not a view into src/th02/score.c (which keeps g_Score const
// outside its own module).

#include "th02/score.h"

extern SCORE fake_Score;
