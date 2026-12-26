#pragma once

#include "core/base/types.h"

// Sets the next threshold from the score; a new game passes 0.
void Extend_Reset(uint32_t score);

// Awards a life below six at each threshold and raises the pellet speed.
void Extend_Update(void);
