#pragma once

#include <stdint.h>

// Supply the original Direct3DCreate8 and Direct3DCreate9 imports and
// record their hooks.
extern uintptr_t g_IatOriginalCreate8;
extern uintptr_t g_IatHookCreate8;
extern uintptr_t g_IatOriginalCreate9;
extern uintptr_t g_IatHookCreate9;
