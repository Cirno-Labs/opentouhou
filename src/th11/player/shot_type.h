#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Owns shot type files: movement speeds, option coordinates and shot lists.
// Preserves the partner-specific layouts and callback indices of each file.

#define SHOT_OPTION_PLACE_COUNT 72

typedef enum : uint8_t {
    SHOT_KIND_PLAIN = 0,
    SHOT_KIND_PIERCING = 1,
    SHOT_KIND_MISSILE = 2,
    SHOT_KIND_SPLASH = 3,
    SHOT_KIND_LASER = 4,
} SHOT_KIND;

// Indices of the file's fire callback table; reserved entries are null.
typedef enum : uint32_t {
    SHOT_FIRE_NONE = 0,
    SHOT_FIRE_HOMING = 1,
    SHOT_FIRE_OPTION_ANGLE = 2,
    SHOT_FIRE_RANDOM_ACCELERATION = 3,
    SHOT_FIRE_RESERVED = 4,
    SHOT_FIRE_COUNT,
} SHOT_FIRE;

// Indices of the separate update callback table.
typedef enum : uint32_t {
    SHOT_MOVE_NONE = 0,
    SHOT_MOVE_HOMING = 1,
    SHOT_MOVE_GRAVITY = 2,
    SHOT_MOVE_OPTION = 3,
    SHOT_MOVE_RESERVED = 4,
    SHOT_MOVE_COUNT,
} SHOT_MOVE;

typedef struct {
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
    SHOT_KIND kind; // retains unknown file values too
    int16_t script; // of the character's ANM, less 5
    int16_t hit_script;
    int16_t sound;
    // Index the original callback tables; the shot runner resolves them.
    SHOT_FIRE on_fire;
    SHOT_MOVE on_update;
    uint32_t other_callback;
    uint32_t on_hit;
} SHOT;

typedef struct {
    int32_t count;
    SHOT *shots;
} SHOT_LIST;

typedef struct {
    float x;
    float y;
} SHOT_OPTION_PLACE;

typedef struct {
    float hit_width;
    float graze_width;
    float item_width;
    float speed;
    float speed_focused;
    float speed_diagonal;
    float speed_diagonal_focused;
    int32_t power_levels;
    int32_t power_unit;
    // Retains the shared coordinate storage, whose layout depends on partner.
    SHOT_OPTION_PLACE options[SHOT_OPTION_PLACE_COUNT];
    int32_t list_count;
    SHOT_LIST *lists;
} SHOT_TYPE;

// Reads a shot type into empty or uninitialized out. Malformed files fail
// the read and leave out empty. Player_FreeShotType frees a successful read.
RESULT Player_ReadShotType(READER *reader, SHOT_TYPE *out);

// Loads a shot type through the mounted game data, leaving out empty on
// failure.
RESULT Player_LoadShotType(const char *path, SHOT_TYPE *out);

// Frees the lists and clears shot_type. Does nothing for an empty shot type.
void Player_FreeShotType(SHOT_TYPE *shot_type);
