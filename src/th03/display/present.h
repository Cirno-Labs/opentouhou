#pragma once

// Presents the completed graphics and digital text layers without changing
// game state, page storage, palettes or blink phase.

#include "core/base/result.h"

RESULT Present_Init(void);
void Present_Shutdown(void);
void Present_Draw(void);
