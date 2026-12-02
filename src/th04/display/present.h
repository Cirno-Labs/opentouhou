#pragma once

#include "core/base/result.h"

// Creates the indexed graphics texture. Releases partial resources on failure.
RESULT Present_Init(void);

void Present_Shutdown(void);

// Presents completed indexed graphics without changing simulation state.
void Present_Draw(void);
