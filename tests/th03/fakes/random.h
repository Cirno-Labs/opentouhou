#pragma once

// A fake th03/random.c: the real generator over test-owned state, so a
// test can poke exact ring bytes and the cursor. src/th03/random.c keeps
// g_Random const outside its module.

#include "th03/random.h"

extern RANDOM_STATE fake_Random;
