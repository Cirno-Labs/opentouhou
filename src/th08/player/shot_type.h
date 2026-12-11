#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Reads th08's shot type files (.sht): a shot type's speeds, boxes, bombs
// and item reach, and its shots by power level. Each shot type has one file
// for unfocused and one for focused play.

typedef enum {
    SHOT_FIRE_PLAIN = 0, // on frames where frame % interval is phase
    // As SHOT_FIRE_HOMING, at the enemy that the homing options chase.
    SHOT_FIRE_ENEMY_HOMING = 1,
    SHOT_FIRE_PLAIN_NO_BOMB = 2, // as SHOT_FIRE_PLAIN, except during a bomb
    // Starts laser phase unless a bomb runs, keeping interval as the
    // trail length.
    SHOT_FIRE_LASER = 4,
    SHOT_FIRE_HOMING = 5, // at the homing target, at 1.5 times its speed
    SHOT_FIRE_AIMED = 6, // turned by the aim angle
    SHOT_FIRE_RANDOM = 7, // up, up to pi / 48 off at random
    // Along the angle of the third option, turned by the shot's angle,
    // except during a bomb.
    SHOT_FIRE_OPTION_AIMED = 8,
} SHOT_FIRE;

typedef enum {
    SHOT_MOVE_NONE = 0,
    // Steers to the homing target for 40 frames at up to 10, or speeds up
    // to 10 without one, and turns along its velocity.
    SHOT_MOVE_HOMING = 1,
    SHOT_MOVE_RISING = 3, // speeds up upwards by a random 0.27 to 0.37
    SHOT_MOVE_LASER = 4,
    SHOT_MOVE_TRAIL_LASER = 5,
} SHOT_MOVE;

typedef enum {
    SHOT_DRAW_PLAIN = 0,
    SHOT_DRAW_TRAIL = 1,
} SHOT_DRAW;

typedef enum {
    SHOT_HIT_PLAIN = 0,
    // Grows and drifts on its first hit, then hits every other frame (every
    // fourth during a spell card), a third as hard and 12% slower each time.
    SHOT_HIT_LINGER = 1,
    SHOT_HIT_SPARK = 2, // bursts an effect every 8 hits
} SHOT_HIT;

typedef enum {
    SHOT_KIND_PLAIN = 0, // kinds 1 and 2 of the file act as 0
    SHOT_KIND_PIERCING = 3,
    SHOT_KIND_LASER = 4,
    SHOT_KIND_TRAIL_LASER = 5,
    SHOT_KIND_PASSING = 6, // flies on unchanged when it hits
} SHOT_KIND;

// Holds one shot of a power level. A laser keeps its trail length in
// interval and its entry of the lasers in phase.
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
    // Draws the shot red while the gauge is at SESSION_GAUGE_HIGH1 when
    // above 0; a hit releases time orbs at SESSION_GAUGE_LOW1 when below 0.
    int16_t side;
    uint8_t option; // 0 for the player, else the option from 1
    SHOT_KIND kind;
    int16_t script;
    int16_t sound; // queued when the shot fires, or -1
    SHOT_FIRE fire;
    SHOT_MOVE move;
    SHOT_DRAW draw;
    SHOT_HIT hit;
} SHOT;

// Holds the shots of a power level, which lasts while the power is below
// max_power.
typedef struct {
    int32_t max_power;
    int32_t count;
    SHOT *shots;
} SHOT_TABLE;

typedef struct {
    float bombs; // a life starts with them
    int32_t bomb_window; // frames to bomb after a hit, at most
    float hitbox_size;
    float graze_size;
    float item_pull_speed;
    float item_collect_size;
    float item_line; // above it, the player draws the items in
    float speed;
    float speed_focused;
    float speed_diagonal;
    float speed_diagonal_focused;
    float item_speed; // scales the velocity of the items
    int32_t table_count;
    SHOT_TABLE *tables;
} SHOT_TYPE;

// Reads a shot type file into *out, which Player_FreeShotType frees. Fails
// on an offset outside the file, a table without shots or without its closing
// shot (interval < 0), an index outside its enum, an option above 4, a laser
// entry above 2, a trail longer than 16, a plain interval of 0, or no table
// past full power (128); *out is then empty.
RESULT Player_ReadShotType(READER *reader, SHOT_TYPE *out);

// Reads the shot type file at path through th08/data.
RESULT Player_LoadShotType(const char *path, SHOT_TYPE *out);

// Frees the tables of shot_type and leaves it empty.
void Player_FreeShotType(SHOT_TYPE *shot_type);
