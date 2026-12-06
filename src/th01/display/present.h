#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"

// Requires the allocator group through Present_Shutdown.
RESULT Present_Init(const ALLOCATOR *allocator);

// Draws the visible graphics page before the optional text plane.
void Present_Draw(bool text_visible);

void Present_Shutdown(void);
