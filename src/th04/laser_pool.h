#pragma once

#include "pc98/zun/math16.h"

typedef struct {
    MATH16_VECTOR origin;
    uint8_t color;
    int16_t maximum_radius;
    int16_t radius_speed;
    int16_t line_frames;
    int16_t static_frames;
} LASER_TEMPLATE;

// Starts MAIN's two-slot thick-laser system and initializes its template.
void LaserPool_Begin(void);
void LaserPool_End(void);

// Clears slot flags, retaining their other fields. Resets template frame,
// flag, radius and speed to their initial values; retains its other fields.
void LaserPool_ResetStage(void);

// Replaces only the fields supplied by boss producers. Uses physical-pixel
// radii and Q12.4 origins. Requires nonnegative maximum radius and positive
// speed; duration and frame comparisons retain signed WORD arithmetic.
void LaserPool_SetTemplate(const LASER_TEMPLATE *value);

// Copies the retained template into the first free slot and queues effect 5.
// Drops the request when both slots are occupied.
void LaserPool_Add(void);

// Advances at the calling boss's update point. Queues effect 6 when a line
// begins growing. Returns a hit fact without checking player invincibility.
bool LaserPool_Update(MATH16_VECTOR player);

// Draws at the calling boss's foreground point, clipped to the playfield.
void LaserPool_Draw(void);
