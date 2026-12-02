#pragma once

#include "core/base/result.h"

// Creates indexed graphics and digital text textures. Releases partial
// resources on failure.
RESULT Present_Init(void);

void Present_Shutdown(void);

// Presents completed graphics and digital text without advancing state.
void Present_Draw(void);
