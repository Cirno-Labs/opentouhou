#pragma once

#include "th01/player.h"
#include "th01/wait.h"

// Clears all state for a new gameplay session.
void Miss_Init(void);

// Validates the sequence's images; keep them unchanged through the miss.
RESULT Miss_ValidateSprites(const PTN *miko, const PTN *stage);

// Starts the miss with lives already taken; suspend actors until Miss_Resume.
void Miss_Begin(const PTN *miko, const PTN *stage);

// Returns true when done. Then clear player.is_hit and set invincibility_time
// to 150.
bool Miss_Resume(const PTN *miko, const PTN *stage, int16_t extra_bombs);
