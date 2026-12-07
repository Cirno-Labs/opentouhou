#pragma once

// A fake th02/enemy_pool.c: every entry point logs its call through fake.h;
// fake_Enemies is test-owned state a test fills and reads directly.

#include "th02/enemy_pool.h"

extern ENEMY_POOL fake_Enemies;
