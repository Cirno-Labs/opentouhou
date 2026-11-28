#pragma once

#include "th02/assets/pictures.h"
#include "th02/draw.h"
#include "th02/palette.h"

// Draws the backdrop and applies its palette, ignoring the file's position
// and color key. Requires disabled charging.
void StageBackdrop_Draw(const STAGE_BACKDROP *backdrop);
