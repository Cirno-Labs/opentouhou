#pragma once

#include "th01/player.h"

// Draws a line. Sets is_hit when its unclipped right or bottom end lies inside
// the player.
void LineBullet_PutAndHitTest(
    int16_t left, int16_t top, int16_t right, int16_t bottom, uint8_t color);
void LineBullet_PutPatternedAndHitTest(
    int16_t left, int16_t top, int16_t right, int16_t bottom, uint8_t color,
    uint16_t pattern);

// Restores the line with Video_LineErase, without a hit test.
void LineBullet_Erase(int16_t left, int16_t top, int16_t right, int16_t bottom);
