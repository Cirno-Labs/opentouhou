#pragma once

// Draws the one shared battle background selected by the right character.

#include "pc98/zun/pi.h"

// Resets the background for a new battle; character is zero-based. Draws
// random numbers directly, leaving the shared ring and its cursor as is.
void Background_Begin(uint8_t character);

// Resets all eighty velocities and the angle, preserving particles,
// periodic mode and RNG across a round retry.
void Background_ResetVelocity(void);
void Background_Update(uint32_t frame, uint16_t result_frame);

// Uses the selected decoded ENEMY picture, 640x192, without changing state.
void Background_Draw(const PI_IMAGE *enemy);
