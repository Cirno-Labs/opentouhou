#pragma once

#include "core/math/vec.h"

#include <stdint.h>

// Scores a photo by what its frame holds: the bullets, enemies and laser
// pieces in it, the photo targets, Aya, and the bullets and lasers near
// her.

typedef enum : uint32_t {
    PHOTO_SCORE_TARGET = 1u << 0, // a photo target in the frame: it scores
    PHOTO_SCORE_SELF = 1u << 1, // Aya in the frame
    PHOTO_SCORE_TWO_SHOT = 1u << 2, // both
    PHOTO_SCORE_BOSS_RATE = 1u << 3, // a photo target in it pulses
    PHOTO_SCORE_NEARBY = 1u << 4, // more than 2 bullets near Aya
    // Bit 5 is the Geometric bonus of the original's flags: never set.
    // At least 100 bullets of one color.
    PHOTO_SCORE_RED = 1u << 6,
    PHOTO_SCORE_PURPLE = 1u << 7,
    PHOTO_SCORE_BLUE = 1u << 8,
    PHOTO_SCORE_CYAN = 1u << 9,
    PHOTO_SCORE_GREEN = 1u << 10,
    PHOTO_SCORE_YELLOW = 1u << 11,
    PHOTO_SCORE_ORANGE = 1u << 12,
    PHOTO_SCORE_COLORFUL = 1u << 13, // at least 20 of each of 3 colors
    PHOTO_SCORE_RAINBOW = 1u << 14, // at least 1 of each of the 7 colors
    PHOTO_SCORE_EMPTY = 1u << 15, // nothing in the frame
    PHOTO_SCORE_NO_BULLETS = 1u << 16, // a target or Aya without bullets
} PHOTO_SCORE_FLAG;

// Holds a photo's score and its breakdown.
typedef struct {
    int32_t score; // a multiple of 10
    int32_t base; // of the bullets, enemies and laser pieces in the frame
    int32_t bullets; // in the frame
    int32_t nearby; // what the bullets and lasers near Aya count
    int32_t nearby_bonus; // shown, but not in score
    // By the distance of the photo target closest to the frame's middle,
    // from 2 within 8 pixels to 1.2 from 96.
    float distance_rate;
    // By how far the pulse of a pulsing photo target in the frame has
    // shrunk: 1.2, up to 1.5.
    float boss_rate;
    uint32_t flags; // PHOTO_SCORE_FLAG
} PHOTO_SCORE;

// Takes the photo framed at center with size, Aya being at aya: counts
// the bullets and lasers near her, keeps the frame for the bullet and
// laser pools' clears, photographs the enemies in it and returns the
// photo's score, scaled by the session's score multiplier.
PHOTO_SCORE PhotoScore_Take(VEC3 center, VEC3 size, VEC3 aya);

// Returns how many shown photo targets the frame at center with size
// holds; the camera's viewfinder turns red while it holds one.
int32_t PhotoScore_CountTargets(VEC3 center, VEC3 size);
