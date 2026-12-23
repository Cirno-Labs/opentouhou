#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/math/vec.h"

#include <stdint.h>

// Reads th10's shot type files (.sht): a shot type's speeds, the places of
// its options and its shots by power level, unfocused and focused. The shots
// name their behaviors by number, which a table of callbacks resolves.

// Counts the power levels, from no option to four.
#define SHOT_LEVEL_COUNT 5
// Counts the rows of option places: 1 + 2 + 3 + 4, one per option of each
// level that has options.
#define SHOT_OPTION_ROW_COUNT 10

typedef struct PLAYER PLAYER;
typedef struct PLAYER_BULLET PLAYER_BULLET;

// Runs as the bullet fires on frame of the fire cycle.
typedef void (*SHOT_ON_FIRE)(
    PLAYER *player, PLAYER_BULLET *bullet, int32_t frame);

// Runs on every update of the bullet, before it moves.
typedef void (*SHOT_ON_UPDATE)(PLAYER *player, PLAYER_BULLET *bullet);

// Returns whether the bullet misses the enemy at pos.
typedef bool (*SHOT_ON_HIT)(PLAYER *player, PLAYER_BULLET *bullet, VEC3 pos);

typedef enum : uint8_t {
    SHOT_KIND_PLAIN = 0,
    // Leaves a growing circle of a third of its damage where it hits.
    SHOT_KIND_SPLASH = 2,
    // Stays out while the shot button is held, one per option, and hits on
    // every fourth frame.
    SHOT_KIND_LASER = 3,
} SHOT_KIND;

// Holds one shot of a power level. It fires on the frames of the fire cycle
// where frame % period is phase.
typedef struct {
    int8_t period;
    int8_t phase;
    int16_t damage;
    float offset_x;
    float offset_y; // from the player, or from the option
    float width;
    float height;
    float angle;
    float speed;
    uint8_t option; // 0 for the player, else the option from 1
    SHOT_KIND kind;
    int16_t script; // of the character's ANM, less 5
    int16_t hit_script; // started as the shot hits, less 5
    int16_t sound; // queued when the shot fires, or -1
    SHOT_ON_FIRE on_fire; // or nullptr
    SHOT_ON_UPDATE on_update;
    SHOT_ON_HIT on_hit;
} SHOT;

typedef struct {
    int32_t count;
    SHOT *shots;
} SHOT_LIST;

// Holds an option's place beside the player.
typedef struct {
    float x;
    float y;
} SHOT_OPTION_PLACE;

// Holds a shot type. The file's hitbox and item sizes are left out: the
// character's own replace them as the player starts.
typedef struct {
    float speed;
    float speed_focused;
    // Hold speed and speed_focused times sin(pi / 4), as the loader computes
    // them; the file's own are unused.
    float speed_diagonal;
    float speed_diagonal_focused;
    // Hold the places of the options, the rows of a level after those of the
    // levels below it.
    SHOT_OPTION_PLACE options[SHOT_OPTION_ROW_COUNT];
    SHOT_OPTION_PLACE options_focused[SHOT_OPTION_ROW_COUNT];
    SHOT_LIST lists[SHOT_LEVEL_COUNT];
    SHOT_LIST lists_focused[SHOT_LEVEL_COUNT];
} SHOT_TYPE;

// Reads a shot type file into *out, which Player_FreeShotType frees. Fails
// unless the file has 10 lists, on a list outside the file or without its
// closing shot (period < 0), a period of 0, an option above 4, a
// callback number outside its table, or a shot of the player that follows
// an option; *out is then empty.
RESULT Player_ReadShotType(READER *reader, SHOT_TYPE *out);

// Reads the shot type file at path through th10/data.
RESULT Player_LoadShotType(const char *path, SHOT_TYPE *out);

// Frees the lists of shot_type and leaves it empty.
void Player_FreeShotType(SHOT_TYPE *shot_type);

// Returns the shots of power, from 0 to SESSION_POWER_MAX: one level per
// 20, the last from 80 on.
const SHOT_LIST *Player_GetShotList(
    const SHOT_TYPE *shot_type, int32_t power, bool focused);
