#pragma once

// A fake th02/background.c: every entry point logs its call through
// fake.h and the few setters store their fields in fake_Background, so a
// neighbour test can set up or assert page scroll and tile state directly.
// fake_Background is test-owned state, not a view into src/th02.

#include "th02/background.h"

extern BACKGROUND fake_Background;
