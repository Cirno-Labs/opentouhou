#pragma once

// A fake pc98/zun/random.c: the real generator over test-owned state, so a
// test can poke exact ring bytes and the cursor. src/pc98/zun/random.c keeps
// g_Random const outside its module.

#include "pc98/zun/random.h"

extern RANDOM_STATE fake_Random;
