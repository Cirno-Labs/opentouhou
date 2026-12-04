#pragma once

#include "core/base/types.h"

// Sets the next threshold from the score as the main scene restarts; a new
// game passes 0, which gives the first threshold.
void Extend_Reset(uint32_t score);

// Awards a life, below the six-life cap, when the score passes the next
// threshold, and raises the pellet speed.
void Extend_Update(void);
