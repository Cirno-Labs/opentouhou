#pragma once

// Owns the one shared battle background selected by the right character.
// Update and Draw both precede the battle's draw-skip branch.

#include "th03/random.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef enum {
    BACKGROUND_NONE,
    BACKGROUND_FIRST,
    BACKGROUND_SECOND,
} BACKGROUND_KIND;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    int16_t auxiliary;
    uint8_t speed;
    uint8_t image;
} BACKGROUND_PARTICLE;

typedef struct {
    BACKGROUND_PARTICLE particles[80];
    BACKGROUND_KIND kind;
    uint16_t phase_frame;
    uint8_t angle;
    bool periodic;
    bool drawing_periodic;
} BACKGROUND_VIEW;

// Starts a new MAIN lifetime; character is zero-based. Uses only direct
// RNG draws, preserving the shared ring and its cursor.
void Background_Begin(RANDOM *random, uint8_t character);
BACKGROUND_VIEW Background_GetView(void);

// Resets all eighty velocities and the angle, preserving particles,
// periodic mode and RNG across a round retry.
void Background_ResetVelocity(void);
void Background_Update(RANDOM *random, uint32_t frame, uint16_t result_frame);

// Uses the selected decoded ENEMY picture, 640x192, without changing state.
void Background_Draw(const PI_IMAGE *enemy);
