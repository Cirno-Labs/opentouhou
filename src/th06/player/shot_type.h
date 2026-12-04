#pragma once

#include "th06/session.h"

#include <stdint.h>

// Holds th06's shot types, which the original compiles in: the speeds of
// a shot type and its shots by power level.

#define SHOT_TABLE_COUNT 9

// Holds one shot of a power level. A shot fires on the frames of the
// burst where frame % interval is phase. A laser instead fires when its
// entry phase of laser_timers is 0, and sets it to interval.
typedef struct {
    int16_t interval;
    int16_t phase;
    float offset_x;
    float offset_y; // from the player, or from the option
    float size_x;
    float size_y;
    float angle;
    float speed;
    int16_t damage;
    uint8_t option; // 0 for the player, else the option from 1
    uint8_t type; // PLAYER_BULLET_TYPE
    int16_t script;
    int16_t sound; // queued when the shot fires, or -1
} SHOT;

// Holds the shots of a power level, which lasts while the power is below
// max_power.
typedef struct {
    int32_t count;
    int32_t max_power;
    const SHOT *shots;
} SHOT_TABLE;

typedef struct {
    float speed;
    float speed_focused;
    const SHOT_TABLE *tables; // SHOT_TABLE_COUNT of them
} SHOT_TYPE;

// Holds the shot types by character * 2 + shot type.
extern const SHOT_TYPE g_ShotTypes[CHARACTER_COUNT * SHOT_TYPE_COUNT];
