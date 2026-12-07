#pragma once

// A fake th02/boss.c: every entry point logs its call through
// fake.h and returns what Fake_SetReturn gave it; Boss_State returns
// fake_Boss, test-owned state a test fills directly.

#include "th02/boss.h"

extern BOSS_STATE fake_Boss;
