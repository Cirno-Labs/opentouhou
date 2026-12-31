#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Reads th11's shot type files (.sht): a shot type's speeds, the places of
// its options and its shots by power level.

#define SHOT_OPTION_PLACE_COUNT 72

typedef enum : uint8_t {
    SHOT_KIND_PLAIN = 0,
    // Flies on through enemies, its damage dropping to a tenth on each hit.
    SHOT_KIND_PIERCING = 1,
    // Deals a third more during a special.
    SHOT_KIND_MISSILE = 2,
    // Leaves a growing circle of a third of its damage where it hits.
    SHOT_KIND_SPLASH = 3,
    // Stays out while the shot button is held, one per firing point, and
    // hits on every fourth frame.
    SHOT_KIND_LASER = 4,
} SHOT_KIND;

// Tells what a shot does as it fires. SHOT_FIRE_RESERVED does nothing.
typedef enum : uint32_t {
    SHOT_FIRE_NONE = 0,
    SHOT_FIRE_HOMING = 1,
    SHOT_FIRE_OPTION_ANGLE = 2,
    SHOT_FIRE_RANDOM_ACCELERATION = 3,
    SHOT_FIRE_RESERVED = 4,
    SHOT_FIRE_COUNT,
} SHOT_FIRE;

// Tells how a shot moves on each update. SHOT_MOVE_RESERVED does nothing.
typedef enum : uint32_t {
    SHOT_MOVE_NONE = 0,
    SHOT_MOVE_HOMING = 1,
    SHOT_MOVE_GRAVITY = 2,
    SHOT_MOVE_OPTION = 3,
    SHOT_MOVE_RESERVED = 4,
    SHOT_MOVE_COUNT,
} SHOT_MOVE;

// Holds one shot of a power level.
typedef struct {
    // Fires on the frames of the fire cycle where frame % period is phase.
    int8_t period;
    int8_t phase;
    int16_t damage;
    float offset_x;
    float offset_y;
    float width;
    float height;
    float angle;
    float speed;
    int8_t option; // 0 for the player, else the option from 1
    SHOT_KIND kind;
    int16_t script; // of the character's ANM, less 5
    int16_t hit_script; // of the character's ANM, less 5
    int16_t sound; // none if negative
    SHOT_FIRE on_fire;
    SHOT_MOVE on_update;
    // Holds a callback that no th11 shot uses. Player_CreateShots refuses
    // a nonzero one.
    uint32_t other_callback;
    // Holds a hit callback that no th11 shot uses, refused like
    // other_callback.
    uint32_t on_hit;
} SHOT;

// Holds the shots that fire together at one power level.
typedef struct {
    int32_t count;
    SHOT *shots;
} SHOT_LIST;

typedef struct {
    float x;
    float y;
} SHOT_OPTION_PLACE;

// Holds a shot type of one character and partner.
typedef struct {
    float hit_width;
    float graze_width;
    float item_width;
    float speed;
    float speed_focused;
    float speed_diagonal;
    float speed_diagonal_focused;
    // Counts the power levels, each adding one option.
    int32_t power_levels;
    // Holds the power that each level takes.
    int32_t power_unit;
    // Holds the places of the options, in rows that each partner lays out
    // its own way.
    SHOT_OPTION_PLACE options[SHOT_OPTION_PLACE_COUNT];
    int32_t list_count;
    // Holds the lists by power level, unfocused then focused. Patchouli has
    // one set of levels per mode instead.
    SHOT_LIST *lists;
} SHOT_TYPE;

// Reads a shot type into out, which Player_FreeShotType frees. A malformed
// file fails the read and leaves out empty.
RESULT Player_ReadShotType(READER *reader, SHOT_TYPE *out);

// Reads the shot type at path in the game data, leaving out empty on
// failure.
RESULT Player_LoadShotType(const char *path, SHOT_TYPE *out);

// Frees the lists and clears shot_type.
void Player_FreeShotType(SHOT_TYPE *shot_type);
