#pragma once

#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Holds the scene's enemies: spawns them from the timelines of the ECL
// file, runs their scripts (ecl/vm.h) each calc and draws their sprites,
// and names the photo targets that the camera follows and scores.

// Holds the scene's enmNN.anm, whose sprites the enemies show.
#define ENEMY_POOL_ANM_SLOT 8
#define ENEMY_POOL_COUNT 128
#define ENEMY_POOL_PHOTO_TARGET_COUNT 8
#define ENEMY_POOL_DRAW_LIST_COUNT 4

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
    // 0 while it runs; a photo sets 1, and its updates count it up until
    // it is removed.
    uint8_t photographed;
    ENEMY_FLAGS flags;
    FRAME_TIMER timer; // since its spawn or opcode 116

    ANM_VM vm;
    ANM_ID effects[2]; // opcode 151
    // Opcode 104's timer, which eases toward the enemy unless
    // flags.effect_frozen is set.
    ANM_ID attached_effect;
    uint8_t turn; // ENEMY_TURN
    uint8_t draw_list;
    ENEMY_SCRIPTS scripts;

    // The held pattern, fired from world_pos plus shot_offset each
    // interval at a player at least the square root of
    // min_shot_distance_squared away, into shooter, which keeps the
    // commands and sounds of the opcodes that set them.
    VEC3 shot_offset;
    int32_t shot_interval;
    FRAME_TIMER shot_timer;
    ECL_INSTR held_shot;
    float min_shot_distance_squared;
    BULLET_SHOOTER shooter;
};

typedef struct {
    ENEMY enemies[ENEMY_POOL_COUNT];
    ENEMY *photo_targets[ENEMY_POOL_PHOTO_TARGET_COUNT];
    int32_t count; // the active enemies after the last calc
} ENEMY_POOL;

extern const ENEMY_POOL *const g_EnemyPool;

// Loads the sprites of enmNN.anm for enemy and the scene's ECL file.
RESULT EnemyPool_Load(int32_t enemy, const char *ecl_path);

// Adds the update element (calc priority 12) and the draw element (draw
// priority 10).
RESULT EnemyPool_Register(void);

// Removes both elements, clears the enemies and frees both files.
void EnemyPool_Remove(void);

// Spawns an enemy on subroutine sub at pos and runs its first frame, with
// life, item and score unless they are negative. Returns nullptr when the
// pool is full or the first frame deletes it.
ENEMY *EnemyPool_Spawn(
    int32_t sub, VEC3 pos, int32_t life, int32_t item, int32_t score,
    bool mirrored);

// Like EnemyPool_Spawn, with vars as its main context's variables.
ENEMY *EnemyPool_SpawnWithVars(
    int32_t sub, VEC3 pos, int32_t life, const ECL_VARS *vars);

// Makes enemy photo target slot, or no photo target when slot is
// negative.
void EnemyPool_SetPhotoTarget(ENEMY *enemy, int32_t slot);

// Removes every enemy that is no photo target.
void EnemyPool_ClearNonTargets(void);

// Restarts each photo target on the subroutine of its ECL slot slot.
void EnemyPool_RestartPhotoTargets(int32_t slot);

// Photographs the enemies that are no photo targets, are shown and touch
// the rectangle, the frame of a photo: each starts its capture subroutine,
// or without one is removed two updates on, and drops five charge items.
// Returns how many it photographed.
int32_t EnemyPool_PhotographRect(VEC3 center, VEC3 size);
