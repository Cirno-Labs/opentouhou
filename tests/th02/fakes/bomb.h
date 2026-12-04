#pragma once

// A fake th02/bomb.c: every entry point logs its call through fake.h.
// fake_Bomb is test-owned state, not a view into src/th02.

#include "th02/bomb.h"

extern BOMB fake_Bomb;
