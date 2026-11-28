#pragma once

#include "th02/assets/pictures.h"
#include "th02/display/palette.h"
#include "th02/ending/ending.h"
#include "th02/input.h"
#include "th02/session.h"

// Draws an image, ignoring its file position, color key and X clipping.
// Requires disabled charging.
void EndingImages_Draw(const ENDING_IMAGES *images, ENDING_IMAGE image);

// Shows the image's palette at the live tone.
void EndingImages_ApplyPalette(const ENDING_IMAGES *images, ENDING_IMAGE image);

// Recolors with Pictures_ReadPalette's partial reads and nibble expansion.
void EndingImages_Recolor(const ENDING_IMAGES *images, ENDING_COLOR color);
