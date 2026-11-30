#pragma once

// Owns the one shared battle background selected by the right character.

#include "th03/random.h"

#include "pc98/zun/pi.h"

// Starts a new MAIN lifetime; character is zero-based. Uses only direct
// RNG draws, preserving the shared ring and its cursor.
void Background_Begin(RANDOM *random, uint8_t character);

// Resets all eighty velocities and the angle, preserving particles,
// periodic mode and RNG across a round retry.
void Background_ResetVelocity(void);
void Background_Update(RANDOM *random, uint32_t frame, uint16_t result_frame);

// Uses the selected decoded ENEMY picture, 640x192, without changing state.
void Background_Draw(const PI_IMAGE *enemy);
