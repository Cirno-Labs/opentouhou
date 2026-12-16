#pragma once

#include "th08/anm.h"
#include "th08/bullet_pool.h"
#include "th08/effect_pool.h"
#include "th08/enemy/ecl/file.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the enemies: walks the timelines of the stage (ecl/file.h) to spawn
// them, moves them, damages them with the player's shots and bombs, kills
// them, drops their items and time orbs, and draws them.

#define ECL_TIMELINE_COUNT 16
#define ECL_THREAD_COUNT 4
#define ECL_INTERP_COUNT 8

// Number the sprites and scripts of enemy.anm and of the enemy ANM of the
// stage, which the enemy scripts start.
#define ENEMY_FIRST_SCRIPT 0x900
#define ENEMY_STAGE_FIRST_SCRIPT 0x9a0

// Selects one of the pattern functions that an enemy script calls once
// (opcode 136) or sets as the frame function of its state (opcode 137).
// Scripts pick them by number, so the numbers are fixed. Each function
// receives the instruction that selected it.
typedef enum {
    ECL_FUNC_NONE = -1,
    // Sets the alpha and radius of the ring of the ASCII layer from ints 0
    // and floats 0.
    ECL_FUNC_SET_RING = 0,
    ECL_FUNC_FLASH = 1,
    ECL_FUNC_BOUNCE_OFF_SIDES = 2,
    ECL_FUNC_START_TWIN_EFFECTS_A = 3,
    ECL_FUNC_BOUNCE_BULLETS = 4,
    ECL_FUNC_END_TWIN_EFFECTS = 5,
    ECL_FUNC_START_TWIN_EFFECTS_B = 6,
    ECL_FUNC_BOUNCE_BULLETS_3 = 7,
    ECL_FUNC_KEEP_FORMATION = 8,
    ECL_FUNC_BEAM_160 = 9,
    ECL_FUNC_FLASH_AND_SHAKE = 10,
    ECL_FUNC_BEAM_240 = 11,
    ECL_FUNC_TOGGLE_MARKED_BULLETS = 12,
    ECL_FUNC_TINT_STAGE_RED = 13,
    ECL_FUNC_CYCLE_MARKED_BULLETS = 14,
    ECL_FUNC_SHAKE = 15,
    ECL_FUNC_MARK_FOLLOWERS_NEAR_BULLETS = 16,
    ECL_FUNC_FLASH_LONG = 17,
    ECL_FUNC_SET_GAME_SPEED = 18, // to 1 / word 1
    ECL_FUNC_GET_PRACTICE_CARD = 19, // into ints 0
    ECL_FUNC_START_TWIN_EFFECTS_C = 20,
    ECL_FUNC_BOUNCE_BULLETS_2 = 21,
    ECL_FUNC_START_RESURRECTION = 22,
    ECL_FUNC_END_SPELL_CARD_NAME = 23,
    ECL_FUNC_GET_CAPTURES = 24, // into ints 0
    ECL_FUNC_BEAM_288 = 25,
    ECL_FUNC_SET_FROZEN = 26,
    ECL_FUNC_BULLETS_TO_ENEMIES = 27,
    ECL_FUNC_SLOW_DOWN = 28, // to 1 / word 1
    ECL_FUNC_END_SLOW_DOWN = 29,
    ECL_FUNC_SET_EFFECT_HOLD = 30,
    ECL_FUNC_DROP_BOMB_OR_LIFE = 31,
    ECL_FUNC_COUNT = 32,
} ECL_FUNC;

// Holds the arguments of a call: ints, then floats.
typedef struct {
    int32_t ints[4];
    float floats[4];
} ECL_CALL_ARGS;

// Hold the variables of one script; spawns copy them whole. Operands
// 10000-10007 name ints, 10016-10023 floats, 10036-10039 ints2,
// 10094-10095 floats2, and 10053-10060 the arguments of a call.
typedef struct {
    int32_t ints[8];
    float floats[8];
    int32_t ints2[4];
    float floats2[2];
    ECL_CALL_ARGS args;
} ECL_VARS;

// Moves one variable along a curve over duration frames.
typedef struct {
    TIMER timer;
    int32_t duration;
    int32_t kind; // 0 to 6 linear, 7 Hermite
    int32_t ease; // ENEMY_EASE
    float from;
    float to;
    float tangent_from;
    float tangent_to;
    // Holds the file's float operand. One that names no float variable
    // takes the values itself.
    float var;
    bool active;
} ECL_INTERP;

// Holds where one script context is. A call saves the whole state.
typedef struct {
    int16_t sub;
    int32_t pc;
    TIMER timer;
    ECL_FUNC frame_func;
    const ECL_INSTR *frame_func_instr; // that set frame_func (opcode 137)
    ECL_VARS vars;
    TIMER wait; // holds the instructions while above 0
    ECL_INTERP interps[ECL_INTERP_COUNT];
    int32_t compare; // the result of the last comparison
    int32_t thread; // the thread it runs as, plus 1; 0 for none
} ECL_STATE;

#define ENEMY_COUNT 0x1e0
#define ENEMY_SPRITE_COUNT 2
#define ENEMY_STACK_DEPTH 16
#define ENEMY_INTERRUPT_COUNT 0x20
#define ENEMY_LASER_COUNT 0x20
#define ENEMY_ORBIT_COUNT 0x18
#define ENEMY_BOSS_COUNT 8
#define ENEMY_LIFE_CALLBACK_COUNT 4
#define ENEMY_TRAIL_COUNT 0x60
#define ENEMY_DRAW_LIST_COUNT 4
#define ENEMY_SIGNAL_COUNT 4

// Holds one of the extra script contexts that run after the main one each
// frame, with its own call stack. Opcode 135 allocates it with Mem_Alloc;
// the pool frees it with Mem_Free.
typedef struct {
    int32_t sub;
    int16_t depth; // the call depth while it runs
    ECL_STATE state;
    ECL_STATE stack[ENEMY_STACK_DEPTH];
} ENEMY_THREAD;

typedef enum {
    ENEMY_MOVE_VELOCITY = 0,
    ENEMY_MOVE_ANGLE = 1, // by angle and speed
    ENEMY_MOVE_TO = 2, // from move.start by move.delta, over move.duration
    ENEMY_MOVE_CIRCLE = 3, // around move.start by move.circle
} ENEMY_MOVE;

// Selects how ENEMY_MOVE_TO eases its progress.
typedef enum {
    ENEMY_EASE_LINEAR = 0,
    ENEMY_EASE_IN = 1, // t squared: speeds up from the start
    ENEMY_EASE_IN3 = 2,
    ENEMY_EASE_IN4 = 3,
    ENEMY_EASE_OUT = 4, // slows down to the end
    ENEMY_EASE_OUT3 = 5,
    ENEMY_EASE_OUT4 = 6,
} ENEMY_EASE;

// Selects what happens when the life of an enemy falls to 0.
typedef enum {
    // Scores, drops the items and frees the enemy.
    ENEMY_DEATH_REMOVE = 0,
    // Scores, drops the items and keeps the enemy, unable to be shot or
    // damaged.
    ENEMY_DEATH_KEEP = 1,
    // Drops the items and keeps the enemy as it is.
    ENEMY_DEATH_DROP = 2,
    // Leaves the enemy 1 life, stops its damage, hides the boss bar and
    // makes a PLAYER_ALIVE player invulnerable for 90 frames. The death
    // mode becomes ENEMY_DEATH_REMOVE.
    ENEMY_DEATH_SURVIVE = 3,
} ENEMY_DEATH;

// Selects the turning script that the sprite shows last.
typedef enum {
    ENEMY_FACING_STILL = 0,
    ENEMY_FACING_LEFT = 1,
    ENEMY_FACING_RIGHT = 2,
    ENEMY_FACING_UNSET = 0xff,
} ENEMY_FACING;

// Selects how the trail of an enemy acts and shows.
typedef enum {
    ENEMY_TRAIL_ON = 1,
    // Shrinks along the trail: its hitboxes and its copies of the sprite.
    ENEMY_TRAIL_NARROW = 2,
    ENEMY_TRAIL_FADE = 4,
    ENEMY_TRAIL_STRIP = 8, // one strip instead of copies of the sprite
    ENEMY_TRAIL_HIDE_HEAD = 0x10, // the main sprite is not drawn
} ENEMY_TRAIL_FLAG;

// Selects the pair of draw lists, and so the draw layer, of an enemy.
typedef enum {
    ENEMY_DRAW_LOW = 0, // priority 8, with list 1
    ENEMY_DRAW_HIGH = 2, // priority 11, with list 3
} ENEMY_DRAW_LIST;

// Holds the flags of an enemy. Scripts set each bool from the lowest bit
// of an int argument, and death from its low 3 bits.
typedef struct {
    ENEMY_MOVE move;
    ENEMY_EASE ease;
    bool hold_fire; // the fire opcodes only set the shooter up
    bool mirrored; // mirrors the horizontal movement
    bool active;
    bool shootable; // touching the player costs it 10 life
    // Lets the shots lower its life. Boss petals drift towards bosses[0]
    // while it is set.
    bool takes_damage;
    // Not drawn, touched or shot; the orbit effects hide with it.
    bool hidden;
    bool hit_by_shots; // Player_CalcDamage tests it
    // Grazes the player every sixth frame, and touching it costs no life.
    // A bonus clear drops an ITEM_STAR from it.
    bool grazeable;
    bool boss; // shown in the boss bar
    bool clamp_pos; // keeps pos within move.bounds_min and bounds_max
    ENEMY_DEATH death;
    bool on_screen; // was inside the play area; leaving it frees the enemy
    bool rotate_sprite; // turns vm with move.angle
    bool no_call_stack; // calls do not save the state
    // Keeps the spell card running when the timer callback starts.
    bool keep_spell_card;
    bool stays_off_screen;
    bool warping_to_boss; // skips the clamp and the move
    bool hidden_by_bomb; // hides the main sprite and skips the damage
    // While a bomb runs or the player is not PLAYER_ALIVE, the update
    // skips the enemy and holds callbacks.timer back.
    bool halted_by_bomb;
    bool halted; // as halted_by_bomb, always
    bool intangible_during_bomb; // skips the contact and damage in a bomb
    // Follows the youkai state of the player (Player_IsYoukai): a change
    // bursts an effect, interrupts attached_effect, plays a sound and
    // moves the enemy to the other draw list.
    bool follows_youkai;
    bool youkai; // the player's youkai state that the enemy last saw
    // Bursts EFFECT 0x26 every other frame while human (follows_youkai).
    bool emits_sparks;
    // Moves origin to the leader's pos each frame, and on release.
    bool pos_relative_to_leader;
    bool released; // left its leader's list; dies in the next update
    bool use_stage_anm; // its sprites run the stage's scripts
    bool has_died; // the death ran; cleared while life is above 0
    bool undying; // never dies, and bonus clears spare it
    // Draws vms at the main sprite's pos_offset rather than their own.
    bool use_main_sprite_offset;
    uint8_t facing; // ENEMY_FACING
} ENEMY_FLAGS;

typedef struct {
    VEC3 pos;
    VEC3 velocity;
    float angle;
} ENEMY_TRAIL_BOX;

typedef struct ENEMY {
    ANM_VM vm;
    // Hold the extra sprites that scripts start: vms[0] under vm, vms[1]
    // over it, turned the opposite way. A sprite is unused while its
    // script_index is negative, and becomes unused when its script ends.
    ANM_VM vms[ENEMY_SPRITE_COUNT];
    // Holds the color of vm between updates. The update puts it back into
    // vm before each step of the script and saves it again after.
    uint32_t color;
    int32_t index; // the slot in g_EnemyPool->enemies

    struct {
        ECL_STATE state;
        ECL_STATE stack[ENEMY_STACK_DEPTH];
        // Hold the context and the call stack that run: state and stack,
        // or a thread's.
        ECL_STATE *current;
        ECL_STATE *current_stack;
        int16_t depth;
        int16_t saved_depth; // that a return to state goes back to
        // Are shared by every subroutine of the enemy: operands 10008 to
        // 10015 and 10024 to 10031.
        int32_t ints[8];
        float floats[8];
        int16_t death_sub; // runs when the enemy dies; negative for none
        int16_t interrupts[ENEMY_INTERRUPT_COUNT]; // their subroutines
        int16_t pending_interrupt; // runs next frame; negative for none
        ENEMY_THREAD *threads[ECL_THREAD_COUNT];
        // Is added to the difficulty mask of the instructions: 0x40 while
        // the player's youkai is in front, else 0x20.
        uint8_t youkai_mask;
    } script;

    struct {
        // Holds the position relative to origin; abs_pos is their sum,
        // where the enemy is shown, hit and tested.
        VEC3 pos;
        VEC3 origin;
        VEC3 abs_pos;
        VEC3 velocity;
        // Hold where the last move started, and how far it went.
        VEC3 prev_pos;
        VEC3 step;
        float angle;
        float angular_velocity;
        float speed;
        float acceleration;
        struct {
            float angle;
            float angular_velocity;
            float radius;
            float radius_velocity;
        } circle;
        VEC3 start;
        VEC3 delta;
        TIMER timer; // counts down move.duration
        int32_t duration;
        VEC2 bounds_min;
        VEC2 bounds_max;
    } move;

    VEC3 hitbox_size;
    // Is also tested while its x is above 0. Outside a bomb, it adds its
    // damage / 1.7, or / 6.5 for the Ghost Team and Yuyuko.
    VEC3 extra_hitbox_size;
    int32_t life;
    int32_t max_life;
    int32_t score;
    int32_t last_damage;
    // While above 0, a boss takes a ninth of the damage and others none.
    TIMER invulnerable_timer;
    // Counts the damage towards a time orb (Player_CalcDamage). Spawns
    // start it at the player's damage_per_time_orb.
    int32_t time_orb_damage;

    struct {
        BULLET_SHOOTER shooter;
        VEC3 offset; // from move.abs_pos
        int32_t interval; // fires every interval frames, when above 0
        TIMER timer;
        float min_distance_sq; // to the player, for the shots to fire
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
        // Holds the fire instruction (96 to 104) that hold_fire kept, which
        // the interval fires again.
        ECL_INSTR fire_instr;
    } shots;

    // Start subroutines when the life falls below one of life, or when
    // timer reaches time. Negative life or time means none. The boss timer
    // shows the seconds to time.
    struct {
        int32_t life[ENEMY_LIFE_CALLBACK_COUNT];
        int32_t life_sub[ENEMY_LIFE_CALLBACK_COUNT];
        int32_t time;
        int32_t time_sub;
        TIMER timer;
        // Holds the life at the start of the phase, and the seconds that
        // the phase's timer had left when it ended.
        int32_t phase_life;
        int32_t phase_seconds_left;
        // Says how near the life is to the next callback, or to 0: 0 far
        // to 3 near. The boss marker flashes faster and the hit sound
        // changes from 2.
        uint8_t proximity;
    } callbacks;

    struct {
        int8_t effect; // an EFFECT_TYPE spawned on death; negative for none
        // Selects the color of the EFFECT_PARTICLE bursts on death and on
        // an item drop.
        uint8_t particle_color;
        // Holds the item dropped on death: an ITEM_TYPE, -1 for the drop
        // table on every third such enemy, or below -1 for none.
        int32_t item;
        int32_t point_items; // dropped around the enemy
        int32_t power_items; // ITEM_POINT instead at full power
    } death;

    // Link the enemies that share their damage with a leader. A leader
    // has no leader and a next follower; its followers list it as leader.
    struct {
        struct ENEMY *leader;
        struct ENEMY *prev;
        struct ENEMY *next;
        int32_t count; // shown by the gui for bosses[0]
    } followers;

    // Takes the enemy's abs_pos each frame, and interrupt 3 as it goes.
    EFFECT *attached_effect;

    uint8_t boss_index; // the slot in g_EnemyPool->bosses
    // Counts down the frame after a hit in which vm shows color2.
    uint8_t hit_flash_frames;
    uint8_t draw_list; // ENEMY_DRAW_LIST
    ENEMY_FLAGS flags;

    // Hold the scripts that the sprite turns with: to still at first, to
    // still from left and from right, to left, to right and one more. With
    // left negative, the sprite never turns.
    struct {
        int16_t still;
        int16_t still_from_left;
        int16_t still_from_right;
        int16_t left;
        int16_t right;
        int16_t extra;
    } turns;

    // Hold the orbit effects that follow the enemy and widen to radius.
    struct {
        EFFECT *effects[ENEMY_ORBIT_COUNT];
        int32_t count;
        float radius;
    } orbits;

    // Holds the positions of the enemy in the last count updates, newest
    // first. Every step-th box is drawn, and every sixth below
    // contact_count touches the player.
    struct {
        uint8_t flags; // ENEMY_TRAIL_FLAG
        int16_t count;
        int16_t contact_count;
        int16_t step;
        ENEMY_TRAIL_BOX boxes[ENEMY_TRAIL_COUNT];
    } trail;

    struct ENEMY *next_drawn;
} ENEMY;

typedef struct {
    ENEMY enemies[ENEMY_COUNT];
    // Holds the enemies that the timelines name, set by ECL.
    ENEMY *bosses[ENEMY_BOSS_COUNT];

    // Count the enemies that drop from the drop table, and select the next
    // item of the table.
    struct {
        uint16_t counter;
        uint16_t index;
    } drops;

    int32_t active_count; // counted by each update

    struct {
        int32_t index; // the next entry
        TIMER time;
    } timelines[ECL_TIMELINE_COUNT];
    // Hold the values that timelines pass each other; -1 for none.
    int32_t signals[ENEMY_SIGNAL_COUNT];
    bool hold_spawns; // the timeline spawns but the always ones wait

    // Counts the updates. Outside dialogue, every 2400 - 240 * lives of
    // them adds 100 to the sub-rank.
    TIMER frames;

    // Is set when the last spawn found no free slot, or its script ended
    // in its first frame.
    bool spawn_failed;

    // Is rebuilt by each update, last enemy first.
    ENEMY *draw_lists[ENEMY_DRAW_LIST_COUNT];
} ENEMY_POOL;

extern const ENEMY_POOL *const g_EnemyPool;

// Adds the update element (priority 11) and the draw elements (priorities
// 8 and 11), and resets g_EnemyPool. Adding loads enemy.anm and the enemy
// ANM of the stage or of the Last Word practised, the enemy script file
// (EnemyEcl_Load), draws the drop counter and the drop index from
// g_Random in that order and moves the boss markers to -999.
RESULT EnemyPool_Register(void);

// Removes the three elements; their removal frees the threads, the
// sprites and the script file, and moves the boss markers to -999.
void EnemyPool_Remove(void);

// Spawns an enemy at pos in the first free slot and starts subroutine
// sub, and runs its first frame. A life of 0 or more replaces the
// script's; a score of 0 or more replaces it. Item is as death.item,
// truncated to a byte. Returns a spare enemy that never runs when no slot
// is free, and the enemy, inactive, when its script ends in that frame.
ENEMY *EnemyPool_Spawn(
    int32_t sub, VEC3 pos, int32_t life, int32_t item, int32_t score,
    bool mirrored);

// Spawns as EnemyPool_Spawn, unmirrored, with the variables vars from the
// start of the subroutine.
ENEMY *EnemyPool_SpawnWithVars(
    int32_t sub, VEC3 pos, int32_t life, int32_t item, int32_t score,
    const ECL_VARS *vars);

// Keeps the position of enemy within its bounds, while flags.clamp_pos is
// set.
void Enemy_ClampPos(ENEMY *enemy);

// Makes the orbit effects of enemy fade out and forgets them.
void Enemy_FadeOutOrbits(ENEMY *enemy);

// Frees the threads of enemy.
void Enemy_FreeThreads(ENEMY *enemy);

// Ends enemy, as its script or its leaving the play area does: releases
// its followers, frees it unless its death mode keeps it, takes it out of
// its boss slot with the boss bar and marker, fades out its orbits, ends
// attached_effect and its callbacks, and frees its threads.
void Enemy_Despawn(ENEMY *enemy);

// Breaks up the followers of enemy and takes it out of its own leader's
// list. With collect, each follower pops its count, opens a hit area,
// bursts time orbs (more for a human alone, fewer for a youkai alone, a
// third of the count during a bomb), drops a time orb unless a boss
// fights outside a spell card, and plays a death sound; enemy then pops
// followers.count twice as large and bursts twice as many orbs. A
// follower collected costs the gauge a twelfth and drops a time orb.
void Enemy_ReleaseFollowers(ENEMY *enemy, bool collect);

// Takes enemy out of its leader's list.
void Enemy_LeaveFollowers(ENEMY *enemy);

// Returns how many enemies follow enemy, 0 for a follower.
int32_t Enemy_CountFollowers(const ENEMY *enemy);

// Kills every active enemy except the bosses and the undying ones, takes
// each out of its leader's list and starts its death subroutine. Each
// grazeable enemy, and every sixth box of its trail, drops a homing
// ITEM_STAR and pops a bonus that starts at 2000 and grows by 30 up to
// max_bonus, yellow from max_bonus. Returns start plus the bonuses.
int32_t EnemyPool_ClearForBonus(int32_t max_bonus, int32_t start);

// Sets hold_spawns: while it is set, the timelines skip the spawns that
// the boss bar also holds back.
void EnemyPool_HoldSpawns(bool hold);

// Makes enemy, or nullptr for none, the boss at index, and records in
// the session whether any boss slot is set.
void EnemyPool_AssignBoss(int32_t index, ENEMY *enemy);
