#pragma once

// A fake th02/display/text.c: the real text-RAM writes and scanout over
// fake_Tram, test-owned state a neighbour test sets up or asserts directly.

#include "th02/display/text.h"

extern TRAM fake_Tram;
