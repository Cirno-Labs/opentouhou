#pragma once

// A fake th02/bullet_pool.c: every entry point logs its call through fake.h and
// returns what Fake_SetReturn gave it. The state below is test-owned, a
// test fills and reads it directly; it is not a view into src/th02.

#include "th02/bullet_pool.h"

extern BULLET_POOL fake_Bullets;
