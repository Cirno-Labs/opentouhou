#pragma once

// The per-frame view of both playfields that gameplay passes to its
// entities: the foreground shifts, the result frame and the battle speed.

#include "core/base/types.h"

typedef struct {
    int16_t foreground_shift[2];
    uint16_t result_frame;
    uint8_t speed;
} PLAYFIELD_FRAME;
