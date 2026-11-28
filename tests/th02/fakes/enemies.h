#pragma once

// A fake th02/enemies.c: every entry point logs its call through fake.h;
// fake_Enemies is test-owned state a test fills and reads directly.

#include "th02/enemies.h"

extern ENEMIES fake_Enemies;
