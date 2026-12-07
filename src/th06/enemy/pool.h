#pragma once

#include "th06/anm.h"
#include "th06/bullet_pool.h"
#include "th06/effect_pool.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the enemies: walks the timeline of the stage (ecl/file.h) to spawn them,
// runs their scripts, moves them, damages them with the shots and the bomb
// of the player, kills them, drops their items and keeps the state of the
// spell card. The sprite of an enemy is part of the simulation: its size
// decides when the enemy is on screen. Drawing comes with graphics.

#define ECL_INT_VAR_COUNT 8
#define ECL_FLOAT_VAR_COUNT 4

// Selects one of the pattern functions that an enemy script calls once
// (opcode 121) or sets as the frame function of its state (opcode 122).
// Scripts select a function by number, so the numbers are fixed. Only the
// functions marked "frame" run as a frame function. A frame function runs
// without an opcode, so one that reads the argument of opcode 121 (0, 1,
// 4, 7, 13 and 16) is fatal as a frame function.
typedef enum {
    ECL_FUNC_NONE = -1,
    ECL_FUNC_FREEZE_BULLETS = 0, // stops the bullets, or sends them drifting
    ECL_FUNC_SHOOT_FROM_RANDOM_POINT = 1,
    ECL_FUNC_STAR_PATTERN = 2, // frame
    ECL_FUNC_GET_SHOT_TYPE_VALUES = 3,
    ECL_FUNC_FREEZE_OR_SEND_OFF = 4, // freezes the game, or sends bullets off
    ECL_FUNC_SIDE_ARC_FANS = 5, // frame
    ECL_FUNC_SPARK_CIRCLE = 6, // frame
    ECL_FUNC_TWO_RING_SHOTS = 7,
    ECL_FUNC_SHOOT_FROM_LARGE_BULLETS = 8,
    ECL_FUNC_SWIRL_STOPPED_BULLETS = 9,
    ECL_FUNC_SPARKS_AND_BOMB_SHIELD = 10, // frame
    ECL_FUNC_SCATTER_STOPPED_BULLETS = 11,
    ECL_FUNC_SHOOT_FROM_LASERS = 12,
    ECL_FUNC_ARENA_CIRCLE_SHOTS = 13,
    ECL_FUNC_SHOOT_ALONG_LASERS = 14,
    ECL_FUNC_BURST_AROUND_LARGE_BULLETS = 15, // frame
    ECL_FUNC_FOLLOW_LIFE = 16,
    ECL_FUNC_COUNT = 17,
} ECL_FUNC;

// Holds where one enemy is in its script. A call or an interrupt saves
// the whole state on the stack of the enemy.
typedef struct {
    int16_t sub; // the subroutine that runs
    int32_t pc; // the next instruction of sub
    TIMER timer;
    ECL_FUNC frame_func; // runs each frame while the enemy has life
    // Hold the variables of the script. Operands -10001 to -10004 name
    // int_vars 0 to 3, -10005 to -10008 float_vars 0 to 3, and -10009 to
    // -10012 int_vars 4 to 7.
    int32_t int_vars[ECL_INT_VAR_COUNT];
    float float_vars[ECL_FLOAT_VAR_COUNT];
    int32_t compare; // the last comparison: -1 less, 0 equal, 1 greater
} ECL_STATE;

#define ENEMY_COUNT 0x100
#define ENEMY_SPRITE_COUNT 8
#define ENEMY_STACK_DEPTH 8
#define ENEMY_INTERRUPT_COUNT 8
#define ENEMY_LASER_COUNT 0x20
#define ENEMY_ORBIT_COUNT 12
#define ENEMY_BOSS_COUNT 8

typedef enum {
    ENEMY_MOVE_VELOCITY = 0, // opcode 44
    ENEMY_MOVE_ANGLE = 1, // by angle and speed, opcodes 45 to 51
    ENEMY_MOVE_TO = 2, // from move.start by move.delta, over move.duration
} ENEMY_MOVE;

// Selects how ENEMY_MOVE_TO eases its progress.
typedef enum {
    ENEMY_EASE_LINEAR = 0,
    ENEMY_EASE_OUT = 1, // slows down to the end
    ENEMY_EASE_OUT4 = 2,
    ENEMY_EASE_IN = 3, // speeds up from the start
    ENEMY_EASE_IN4 = 4,
} ENEMY_EASE;

// Selects what happens when the life of an enemy that can be shot falls
// to 0.
typedef enum {
    // Scores, drops the item and frees the enemy.
    ENEMY_DEATH_REMOVE = 0,
    // Scores, drops the item and keeps the enemy, unable to be shot.
    ENEMY_DEATH_KEEP = 1,
    // Drops the item and keeps the enemy as it is.
    ENEMY_DEATH_DROP = 2,
    // Leaves the enemy 1 life, stops its damage and hides the boss bar.
    // The death mode becomes ENEMY_DEATH_REMOVE.
    ENEMY_DEATH_SURVIVE = 3,
} ENEMY_DEATH;

// Selects the turning script that the sprite shows last.
typedef enum {
    ENEMY_FACING_STILL = 0,
    ENEMY_FACING_LEFT = 1,
    ENEMY_FACING_RIGHT = 2,
    ENEMY_FACING_UNSET = 0xff, // set by opcode 98
} ENEMY_FACING;

// Holds the flags of an enemy. Scripts set each bool from the lowest bit
// of an int argument, and death from its low 3 bits.
typedef struct {
    ENEMY_MOVE move;
    ENEMY_EASE ease;
    bool hold_fire; // the fire opcodes only set the shooter up
    bool mirrored; // mirrors the horizontal movement
    bool active;
    bool shootable;
    bool contact_damage; // touching the player costs the enemy 10 life
    bool on_screen; // was inside the play area; leaving it frees the enemy
    bool boss; // shown in the boss bar
    bool takes_damage;
    ENEMY_DEATH death;
    bool clamp_pos; // keeps pos within move.bounds_min and bounds_max
    bool rotate_sprite; // turns vm with move.angle
    bool no_call_stack; // calls and interrupts do not save the state
    bool hidden; // not drawn, not damaged and not killed
    // Keeps the spell card running and the bullets in place when the
    // timer callback starts.
    bool keep_spell_card;
    uint8_t facing; // ENEMY_FACING
} ENEMY_FLAGS;

typedef struct ENEMY {
    ANM_VM vm;
    // Hold the extra sprites that scripts start. A sprite is unused while
    // its script_index is negative, and becomes unused when its script
    // ends.
    ANM_VM vms[ENEMY_SPRITE_COUNT];
    // Holds the color of vm between updates. The update puts it back into
    // vm before each step of the script and saves it again after, so a
    // color that the enemy script gives vm before the step is lost.
    uint32_t color;

    struct {
        ECL_STATE state;
        ECL_STATE stack[ENEMY_STACK_DEPTH];
        int32_t depth;
        int32_t death_sub; // runs when the enemy dies; negative for none
        int32_t interrupts[ENEMY_INTERRUPT_COUNT]; // their subroutines
        int32_t pending_interrupt; // runs next frame; negative for none
    } script;

    struct {
        VEC3 pos;
        VEC3 velocity;
        float angle;
        float angular_velocity;
        float speed;
        float acceleration;
        VEC3 start;
        VEC3 delta;
        TIMER timer; // counts down move.duration
        int32_t duration;
        VEC2 bounds_min;
        VEC2 bounds_max;
    } move;

    VEC3 hitbox_size;
    int32_t life;
    int32_t max_life;
    int32_t score;

    struct {
        BULLET_SHOOTER shooter;
        VEC3 offset; // from move.pos
        int32_t interval; // fires shooter every interval frames, when above 0
        TIMER timer;
        // Hold how the speeds and counts of the shots grow with the rank:
        // what is added at rank 0 and at rank 32.
        float rank_speed_low;
        float rank_speed_high;
        int16_t rank_columns_low;
        int16_t rank_columns_high;
        int16_t rank_rows_low;
        int16_t rank_rows_high;
        BULLET_SHOOTER laser_shooter;
        LASER *lasers[ENEMY_LASER_COUNT];
        int32_t laser_index; // where the next laser goes in lasers
    } shots;

    // Start subroutines when the life falls below life or when timer
    // reaches time. Negative life or time means none. The boss timer
    // shows the seconds to time.
    struct {
        int32_t life;
        int32_t life_sub;
        int32_t time;
        int32_t time_sub;
        TIMER timer; // stops while the game is frozen
    } callbacks;

    struct {
        uint8_t effect; // an EFFECT_TYPE spawned on death
        // Selects the color of the EFFECT_PARTICLE bursts on death and on
        // an item drop.
        uint8_t particle_color;
        // Holds the item dropped on death: an ITEM_TYPE, -1 for the drop
        // table on every third such enemy, or below -1 for none.
        int8_t item;
    } death;

    uint8_t boss_index; // the slot in g_EnemyPool.bosses
    uint8_t hit_flash_frames; // counts down the flash of the sprite after a hit
    // Counts down the frames after a bomb in which
    // ECL_FUNC_SPARKS_AND_BOMB_SHIELD keeps the enemy unable to be shot.
    TIMER shield_timer;
    ENEMY_FLAGS flags;

    // Hold the scripts, from 0x100, that the sprite turns with: to still
    // at first, to still from left and from right, to left and to right.
    // With left negative, the sprite never turns.
    struct {
        int16_t still;
        int16_t still_from_left;
        int16_t still_from_right;
        int16_t left;
        int16_t right;
    } turns;

    // Hold the orbit effects that follow the enemy and widen to radius.
    struct {
        EFFECT *effects[ENEMY_ORBIT_COUNT];
        int32_t count;
        float radius;
    } orbits;

    // Hold the circle of ECL_FUNC_SPARK_CIRCLE.
    struct {
        float angle;
        TIMER timer;
    } sparks;
} ENEMY;

typedef enum {
    ENEMY_SPELL_NONE = 0,
    ENEMY_SPELL_RUNNING = 1,
    ENEMY_SPELL_TIMED_OUT = 2, // the timer callback started during it
} ENEMY_SPELL;

typedef struct {
    ENEMY enemies[ENEMY_COUNT];
    // Holds the enemies that the timeline names, set by opcode 101.
    ENEMY *bosses[ENEMY_BOSS_COUNT];

    // Count the enemies that drop from the drop table, and select the next
    // item of the table.
    struct {
        uint16_t counter;
        uint16_t index;
    } drops;

    struct {
        ENEMY_SPELL state;
        // Is cleared when the player dies or bombs, and when the timer
        // callback starts.
        bool capturable;
        // Is set, at each bomb, to whether a spell card runs. It stays set
        // after the spell card ends, until the next bomb. During a spell
        // card, the bomb deals a third of its damage while this is set and
        // none otherwise.
        bool bombed;
        int32_t index;
        int32_t bonus;
    } spell_card;

    struct {
        int32_t index; // the next entry
        TIMER time;
    } timeline;
} ENEMY_POOL;

extern const ENEMY_POOL *const g_EnemyPool;

// Adds the update element (priority 9) and the draw element (priority 6),
// and resets g_EnemyPool. Adding loads the enemy sprites of
// g_Session->run.stage and draws the first drop counter and drop index
// from g_Random.
RESULT EnemyPool_Register(void);

// Removes both elements and releases the enemy sprites.
void EnemyPool_Remove(void);

// Loads the enemy script file of the stage (EnemyEcl_Load).
RESULT EnemyPool_Load(void);

// Frees the file loaded by EnemyPool_Load.
void EnemyPool_Free(void);

// Spawns an enemy at pos in the first free slot, starts subroutine sub
// and runs its first frame. A life or score of 0 or more replaces the
// script's. Item is as death.item, truncated to a byte. Returns the
// enemy, or a spare enemy that never runs when no slot is free.
ENEMY *EnemyPool_Spawn(
    int32_t sub, VEC3 pos, int16_t life, int16_t item, int32_t score);

// Keeps the position of enemy within its bounds, while flags.clamp_pos is
// set.
void Enemy_ClampPos(ENEMY *enemy);

// Renews sprite presentation identities after an instant position change.
void Enemy_RenewPresentation(ENEMY *enemy);

// Makes the orbit effects of enemy fade out and forgets them.
void Enemy_FadeOutOrbits(ENEMY *enemy);

// Kills every active enemy except the bosses: sets its life to 0, and
// starts the death subroutine of one that cannot be shot.
void EnemyPool_KillAll(void);

// Starts spell card index, worth bonus if captured.
void EnemyPool_StartSpellCard(int32_t index, int32_t bonus);

void EnemyPool_EndSpellCard(void);

// Makes the running spell card uncapturable.
void EnemyPool_FailSpellCard(void);

// Makes the running spell card uncapturable and records the bomb.
void EnemyPool_BombSpellCard(void);

// Makes enemy, or nullptr for none, the boss at index.
void EnemyPool_AssignBoss(int32_t index, ENEMY *enemy);
