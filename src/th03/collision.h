#pragma once

// Keeps two 144x184 collision maps, with one bit per 2x2 playfield pixels.
// Coordinates are Q12.4; widths, heights and scan sizes are in map tiles.

#include "pc98/zun/math16.h"

// Clears the maps and the last hit position for a new battle.
void Collision_Init(void);

// Clears maps for a new update, keeping the last successful query position.
void Collision_Clear(void);
MATH16_VECTOR Collision_GetLastHit(void);

// Marks every fourth row of a centered rectangle, clipping its columns
// and rows. A zero-height rectangle still marks its first row.
void Collision_MarkRectangle(
    uint8_t player, MATH16_VECTOR center, uint16_t width, uint16_t height);

// Marks consecutive rows from top; zero height continues to the bottom.
void Collision_MarkColumn(uint8_t player, MATH16_VECTOR top, uint16_t height);

// Marks a sloped band on every other row, from row 183 through row 3.
// Endpoints and width must keep its bits inside the playfield.
void Collision_MarkSlope(
    uint8_t player, int16_t left, int16_t right, uint8_t width);

// Reports the containing eight-tile column and scan rectangle's top,
// leaving position untouched on a miss. Wide left-edge scans retain their
// gameplay-relevant palette, math and runtime aliases for the reference
// DOS profile. Tone is the simulation's current palette tone.
bool Collision_Query(
    uint8_t player, MATH16_VECTOR center, uint16_t size, int16_t tone,
    MATH16_VECTOR *position);
