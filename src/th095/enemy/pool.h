#pragma once

#include "th095/anm.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/frame_timer.h"

#include "core/math/vec.h"

#include <stdint.h>

// Holds an enemy: where it is and how it moves, its life, its sprite and
// its script, which ecl/vm.h runs.

// Holds the scene's enmNN.anm, whose sprites the enemies show.
#define ENEMY_POOL_ANM_SLOT 8

// Selects how an enemy moves each frame.
typedef enum {
    ENEMY_MOVE_VELOCITY = 0,
    ENEMY_MOVE_POLAR = 1, // by angle and speed
    ENEMY_MOVE_TO = 2, // eased toward a point over move_duration frames
    ENEMY_MOVE_ORBIT = 3,
} ENEMY_MOVE;

// Selects the sprite script that an enemy turned to last.
typedef enum {
    ENEMY_TURN_IDLE = 0,
    ENEMY_TURN_LEFT = 1,
    ENEMY_TURN_RIGHT = 2,
    ENEMY_TURN_UNSET = 0xff,
} ENEMY_TURN;

// Holds the sprite scripts that an enemy turns between as it moves; -1
// for none.
typedef struct {
    int16_t idle;
    int16_t idle_from_left;
    int16_t idle_from_right;
    int16_t left;
    int16_t right;
    int16_t extra; // opcode 62
} ENEMY_SCRIPTS;

typedef struct {
    bool active;
    bool photo_target;
    bool collidable; // touching it hits Aya
    bool hidden; // drawn in no list, and no photo target
    bool untargetable; // no photo target
    bool hold_fire; // HOLD_FIRE keeps the pattern for the interval
    bool mirrored; // moves mirrored in x
    bool bounded; // clamped into bounds
    bool entered; // has been inside the play area
    bool stays_offscreen; // never removed outside the play area
    bool alt_anm; // the scripts are of the alternate ANM file
    bool effect_frozen; // the attached effect stays where it is
    ENEMY_MOVE move;
    ECL_EASE move_ease;
} ENEMY_FLAGS;

typedef struct ENEMY ENEMY;

struct ENEMY {
    ENEMY *next_in_list; // the next enemy of its draw list
    ECL_SCRIPT script;

    // world_pos is pos + pos_offset, as the scripts read it; pos_delta is
    // the last frame's movement.
    VEC3 pos;
    VEC3 pos_offset;
    VEC3 world_pos;
    VEC3 prev_pos;
    VEC3 pos_delta;
    VEC3 velocity;
    float angle;
    float angular_velocity;
    float speed;
    float acceleration;
    // An orbit of orbit_radius around move_origin, or a timed move from
    // move_origin by move_delta over move_duration frames.
    float orbit_angle;
    float orbit_angular_velocity;
    float orbit_radius;
    float radial_velocity;
    VEC3 move_origin;
    VEC3 move_delta;
    FRAME_TIMER move_timer;
    int32_t move_duration;
    VEC2 bounds_min;
    VEC2 bounds_max;

    VEC3 hitbox_size;
    VEC3 extra_hitbox_size;
    int32_t life;
    int32_t max_life;
    int32_t phase_life;
    int32_t score;
    int32_t item;
    int32_t index;
    int32_t timeline_args[2];
    uint8_t photo_slot;
    ENEMY_FLAGS flags;
    FRAME_TIMER timer; // since its spawn or opcode 116

    ANM_VM vm;
    ANM_ID effects[2]; // opcode 151
    uint8_t turn; // ENEMY_TURN
    uint8_t draw_list;
    ENEMY_SCRIPTS scripts;

    // The held pattern, fired from world_pos plus shot_offset each
    // interval at a player at least the square root of
    // min_shot_distance_squared away.
    VEC3 shot_offset;
    int32_t shot_interval;
    FRAME_TIMER shot_timer;
    ECL_INSTR held_shot;
    float min_shot_distance_squared;
};
