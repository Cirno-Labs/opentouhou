#pragma once

#include <stdint.h>

// Supplies the original Direct3DCreate8 import and records its hook.
extern uintptr_t g_IatOriginalCreate8;
extern uintptr_t g_IatHookCreate8;
