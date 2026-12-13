#pragma once

#include "th09/side.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/math/vec.h"

#include <stdint.h>

// Reads th09's shot type files (.sht): a character's speeds, boxes, charge
// and spell names, and its shot tables, whose shots name their callbacks
// (shots.h) by index.

struct PLAYER_BULLET;
struct SHOT;

// A shot's callbacks. fire returns whether it fired into bullet on frame;
// update returns whether the bullet ends; hit runs as it hits at pos and
// returns whether it passes on without damage.
typedef bool (*SHOT_FIRE)(
    SIDE_ID side, struct PLAYER_BULLET *bullet, int32_t frame,
    const struct SHOT *shot);
typedef bool (*SHOT_UPDATE)(SIDE_ID side, struct PLAYER_BULLET *bullet);
typedef void (*SHOT_DRAW)(SIDE_ID side, struct PLAYER_BULLET *bullet);
typedef bool (*SHOT_HIT)(SIDE_ID side, struct PLAYER_BULLET *bullet, VEC3 pos);

#define SHOT_FIRE_COUNT 9
#define SHOT_UPDATE_COUNT 8
#define SHOT_DRAW_COUNT 4
#define SHOT_HIT_COUNT 4

typedef struct SHOT {
    int16_t frame; // of the table's run that fires it
    float offset_x;
    float offset_y;
    float size_x;
    float size_y;
    float angle;
    float speed;
    int16_t damage;
    int16_t option; // fires from the player at 0, else option - 1
    int16_t type;
    int16_t script; // of the character's ANM, from 5
    int16_t sound; // or -1
    SHOT_FIRE fire;
    SHOT_UPDATE update;
    SHOT_DRAW draw;
    SHOT_HIT hit;
} SHOT;

typedef struct {
    const SHOT *shots;
    int32_t count;
} SHOT_TABLE;

#define SHOT_TYPE_SPELL_NAME_SIZE 0x40

// A character's shot type: table 0 fires as shoot is pressed, table 1
// while a charged attack fires.
typedef struct {
    float hitbox_size;
    float graze_size;
    float near_size;
    float speed;
    float speed_focused;
    float speed_diagonal;
    float speed_diagonal_focused;
    float charge_speed; // charge per frame, times the game speed
    float charge_frames; // that a charged attack fires
    char spell_names[3][SHOT_TYPE_SPELL_NAME_SIZE]; // by boss attack level
    SHOT_TABLE *tables;
    int32_t table_count;
} SHOT_TYPE;

// Reads a shot type from reader into out. On failure out holds nothing.
RESULT Player_ReadShotType(READER *reader, SHOT_TYPE *out);

// Reads the shot type at path through Host_GetFiles.
RESULT Player_LoadShotType(const char *path, SHOT_TYPE *out);

// Frees what Player_ReadShotType read into shot_type, and clears it.
void Player_FreeShotType(SHOT_TYPE *shot_type);
