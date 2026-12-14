#pragma once

#include "th09/anm.h"
#include "th09/bullet_pool.h"
#include "th09/effect_pool.h"
#include "th09/enemy/ecl/file.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs each side's enemies: spawns them from the timelines (timeline.h)
// and the other side's spirits and attacks, damages them with the player's
// shots, kills them into combos and spirits for the other side.

// The sprites and scripts of enemy.anm, in ANM_SLOT_ENEMY, are numbered
// from this: after etama.anm's, below the world files' 0x400.
#define ENEMY_FIRST_SCRIPT 0x300

#define ENEMY_COUNT 0x80
#define ENEMY_SPRITE_COUNT 2
#define ENEMY_STACK_DEPTH 16
#define ENEMY_INTERRUPT_COUNT 0x20
#define ENEMY_ORBIT_COUNT 0x18
#define ENEMY_BOSS_COUNT 4
#define ENEMY_LIFE_CALLBACK_COUNT 4
#define ENEMY_LASER_COUNT 0x20
#define ENEMY_TRAIL_COUNT 0x60
#define ENEMY_DRAW_LIST_COUNT 4

// Holds the arguments of a call: ints, then floats.
typedef struct {
    int32_t ints[4];
    float floats[4];
} ECL_CALL_ARGS;

// Hold the variables of one script; spawns copy them whole.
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
    float var;
    bool active;
} ECL_INTERP;

// Holds where one script context is. A call saves the whole state.
typedef struct {
    ECL_FILE file;
    int16_t sub;
    int32_t pc;
    TIMER timer;
    // Holds the count that a conditional jump replaced, while jumped is
    // set: the original's jump sets the count but not the fraction that
    // the timer's next step recomputes the count from.
    int32_t unjumped_time;
    bool jumped;
    ECL_FUNC frame_func; // runs each frame
    const ECL_INSTR *frame_func_instr; // that set frame_func (opcode 137)
    ECL_VARS vars;
    TIMER wait; // holds the instructions while above 0
    ECL_INTERP interps[ECL_INTERP_COUNT];
    int32_t compare; // the result of the last comparison
    int32_t thread; // the thread it runs as, plus 1; 0 for none
} ECL_STATE;

// Holds one of the extra script contexts that run after the main one each
// frame, with its own call stack. The pool frees it with Mem_Free.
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
    ENEMY_EASE_IN = 1,
    ENEMY_EASE_IN3 = 2,
    ENEMY_EASE_IN4 = 3,
    ENEMY_EASE_OUT = 4,
    ENEMY_EASE_OUT3 = 5,
    ENEMY_EASE_OUT4 = 6,
} ENEMY_EASE;

// Selects what happens when the life of an enemy falls to 0.
typedef enum {
    // Scores, drops and frees the enemy.
    ENEMY_DEATH_REMOVE = 0,
    // Scores, drops and keeps the enemy, unable to be shot or damaged.
    ENEMY_DEATH_KEEP = 1,
    // Drops and keeps the enemy as it is.
    ENEMY_DEATH_DROP = 2,
    // Leaves the enemy 1 life and stops its damage, and makes a
    // PLAYER_ALIVE player invulnerable for 90 frames. The death mode
    // becomes ENEMY_DEATH_REMOVE.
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
    ENEMY_DRAW_LOW = 0, // priority 0xa + side, with list 1
    ENEMY_DRAW_HIGH = 2, // priority 0x11 + side, with list 3
} ENEMY_DRAW_LIST;

// Holds the flags of an enemy. Scripts set each bool from the lowest bit
// of an int argument, and death from its low 3 bits.
typedef struct {
    ENEMY_MOVE move;
    ENEMY_EASE ease;
    bool active;
    bool boss; // holds a slot in bosses
    bool shootable; // its body is a threat to the player
    bool takes_damage; // the shots lower its life
    // Not drawn, touched or shot; the orbit effects hide with it.
    bool hidden;
    bool hidden_by_bomb; // hides the main sprite and skips the damage
    bool hit_by_shots; // Player_CalcDamage tests it
    bool grazeable; // a bonus clear pops a bonus at it
    // Dies on its next update without dropping anything, as the other
    // side's boss attack starts over its boss.
    bool cancelled;
    bool hold_fire; // the fire opcodes only keep their instruction
    // Takes the sprite scripts from the other side's character's ANM.
    bool use_character_anm;
    bool mirrored; // mirrors the horizontal movement
    bool clamp_pos; // keeps pos within move.bounds_min and bounds_max
    ENEMY_DEATH death;
    bool kept_dead; // ENEMY_DEATH_KEEP ran
    bool on_screen; // was inside the play area; leaving it frees the enemy
    bool rotate_sprite; // turns vm with move.angle
    bool no_call_stack; // calls do not save the state
    bool keep_spell_card;
    bool stays_off_screen;
    bool warping_to_boss; // skips the clamp and the move
    // While the player is not PLAYER_ALIVE, the update skips the enemy and
    // holds callbacks.timer back.
    bool halted_by_bomb;
    bool halted; // as halted_by_bomb, always
    bool intangible_during_bomb;
    bool has_died; // the death ran; cleared while life is above 0
    bool undying; // never dies, and bonus clears spare it
    // Draws vms at the main sprite's pos_offset rather than their own.
    bool use_main_sprite_offset;
    bool uncounted; // never holds the next timeline back; set by ECL
    // Set by ENEMY_TIMELINE_SPAWN_LEAD; the first lead is the CPU's
    // target.
    bool lead;
    // The level of the boss attack it belongs to, 1 to 3, or 0; level 1
    // and 2 enemies run on while the side is frozen. EnemyPool_HasBoss
    // looks for level 3.
    uint8_t attack_level;
    // The level of a spirit, 1 to 7, or 0 for none. Spirits take damage
    // their own way and, killed by shots, send a stronger spirit to the
    // other side.
    uint8_t spirit;
    // Holds an item for the side that kills it: one of the rank's pairs.
    bool item_carrier;
    // Moves by velocity2, unmirrored, puffs smoke every other frame and
    // bursts into bullets once burst_timer passes the side's burst_frames.
    bool bursting;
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
    SIDE_ID side;
    int32_t index; // the slot in its side's enemies

    struct {
        ECL_STATE state;
        ECL_STATE stack[ENEMY_STACK_DEPTH];
        // Hold the context and the call stack that run: state and stack,
        // or a thread's.
        ECL_STATE *current;
        ECL_STATE *current_stack;
        int16_t depth;
        int16_t saved_depth; // that a return to state goes back to
        // Are shared by every subroutine of the enemy.
        int32_t ints[8];
        float floats[8];
        int16_t death_sub; // runs when the enemy dies; negative for none
        int16_t interrupts[ENEMY_INTERRUPT_COUNT]; // their subroutines
        int16_t pending_interrupt; // runs next frame; negative for none
        ENEMY_THREAD *threads[ECL_THREAD_COUNT];
        uint8_t difficulty_mask_extra; // added to the instructions' mask
    } script;

    struct {
        // Holds the position relative to origin; abs_pos is their sum,
        // where the enemy is shown, hit and tested.
        VEC3 pos;
        VEC3 origin;
        VEC3 abs_pos;
        VEC3 velocity;
        VEC3 velocity2; // ENEMY_FLAGS.bursting's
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
    VEC3 extra_hitbox_size; // is also tested while its x is above 0
    int32_t life;
    int32_t max_life;
    int32_t score;
    int32_t last_damage;
    // While above 0, a boss takes a ninth of the damage and others none.
    TIMER invulnerable_timer;
    // Hold the last frame's damage of Player_CalcDamage's two kinds: the
    // bullets' and the spell areas'.
    int32_t bullet_damage;
    int32_t spell_damage;

    struct {
        ECL_INSTR fire_instr; // fires every interval; hold_fire keeps it
        BULLET_SHOOTER shooter;
        VEC3 offset; // from move.abs_pos
        int32_t interval; // fires every interval frames, when above 0
        TIMER timer;
        float min_distance_sq; // to the player, for the shots to fire
        // Hold how the speeds and counts of the shots grow with the rank:
        // what is added at the lowest rank and at the highest.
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

    // Start subroutines when the life falls below one of life, or when
    // timer reaches time. Negative life or time means none.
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
        // Says how near the life is to the next callback: 0 far to 3 near.
        // The hit sound changes from 2.
        uint8_t proximity;
    } callbacks;

    struct {
        // Selects the death's EFFECT_TYPE, from 0x14, and the size of the
        // clear circle; negative for none.
        int8_t effect;
        uint8_t effect2; // set with effect by ECL; nothing reads them
        uint8_t effect3;
        int32_t item; // what an item carrier gives, 0 to 3
        int32_t point_items; // set by ENEMY_TIMELINE_SPAWN_ITEMS
        int32_t power_items;
    } death;

    TIMER burst_timer; // ENEMY_FLAGS.bursting's

    uint8_t boss_index; // the slot in its side's bosses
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

// Holds a side's enemies.
typedef struct {
    // The enemies, and a spare that the spawns return when every slot is
    // in use. The update never runs the spare.
    ENEMY enemies[ENEMY_COUNT + 1];
    ENEMY *bosses[ENEMY_BOSS_COUNT];

    // Count, in each update, the active enemies: all of them, those that
    // hold the next timeline back (no spirit, attack or uncounted flag),
    // those of an attack and the spirits.
    int32_t active_count;
    int32_t holding_count;
    int32_t attack_count;
    int32_t spirit_count;
    // Counts the updates since the player last focused; 0 while it does.
    TIMER unfocused_frames;
    TIMER frames; // counts the updates

    // Hold, after each update, the enemy that the CPU aims at (the boss of
    // level 3, an item carrier, a burst or the first lead) and the first
    // active enemy.
    ENEMY *target;
    ENEMY *first;
    // How long a burst waits: 200 frames on Cirno's side, else 160.
    int32_t burst_frames;

    // Is set when the last spawn found no free slot, or its script ended in
    // its first frame.
    bool spawn_failed;

    // Is rebuilt by each update, last enemy first.
    ENEMY *draw_lists[ENEMY_DRAW_LIST_COUNT];
} ENEMY_POOL;

// The enemies of SIDE_P1 and SIDE_P2.
extern const ENEMY_POOL *const g_EnemyPools;

// Adds side's update element (priority 0xa + side) and draw elements
// (0xa + side and 0x11 + side), and resets the side's pool. Adding loads
// the enemy ANM of the stage into ANM_SLOT_ENEMY unless the other side
// did, the scripts (EnemyEcl_Load) and the timelines (EnemyTimeline_Load), in
// that order, and sets burst_frames by side's character.
RESULT EnemyPool_Register(SIDE_ID side);

// Removes side's three elements; their removal frees the threads, the
// enemy ANM and the scripts.
void EnemyPool_Remove(SIDE_ID side);

// Ends side's enemies and starts its timelines again for a new round
// (EnemyTimeline_Reset).
void EnemyPool_Reset(SIDE_ID side);

// Spawns an enemy of side at pos in the first free slot and starts
// subroutine sub of file, mirrored if mirrored, and runs its first frame.
// A life of 0 or more replaces the script's; a score of 0 or more replaces
// it. Returns the side's spare enemy when no slot is free, and the enemy,
// inactive, when its script ends in that frame.
ENEMY *EnemyPool_Spawn(
    SIDE_ID side, ECL_FILE file, int32_t sub, VEC3 pos, int32_t life,
    int32_t item, int32_t score, bool mirrored);

// Spawns as EnemyPool_Spawn, unmirrored, with the variables vars from the
// start of the subroutine.
ENEMY *EnemyPool_SpawnWithVars(
    SIDE_ID side, ECL_FILE file, int32_t sub, VEC3 pos, int32_t life,
    int32_t item, int32_t score, const ECL_VARS *vars);

// Spawns a pair of item carriers, one per side, holding item, as the rank
// does every 10000 of its gauge.
void EnemyPool_SpawnItemCarriers(int32_t item);

// Spawns a spirit of level on side at pos, as a spirit sent by the other
// side lands: subroutine sub of enemy.ecl, aimed at the player one time in
// 5 (in 4 against Mystia), else straight down, give or take a little.
// Nothing spawns while the round is decided or side has 10 spirits.
void EnemyPool_SpawnSpirit(
    SIDE_ID side, int32_t sub, int32_t level, VEC3 pos, float acceleration);

// Makes enemy side's boss at index, or empties that slot for nullptr.
void EnemyPool_SetBoss(SIDE_ID side, int32_t index, ENEMY *enemy);

// Has side's boss at index run interrupt next frame. The boss must be set.
void EnemyPool_InterruptBoss(SIDE_ID side, int32_t index, int16_t interrupt);

// Returns the first active enemy of side whose attack level is level, or
// nullptr.
ENEMY *EnemyPool_FindAttack(SIDE_ID side, int32_t level);

// Keeps the position of enemy within its bounds, while flags.clamp_pos is
// set.
void Enemy_ClampPos(ENEMY *enemy);

// Makes the orbit effects of enemy fade out and forgets them.
void Enemy_FadeOutOrbits(ENEMY *enemy);

// Frees the threads of enemy.
void Enemy_FreeThreads(ENEMY *enemy);

// Ends enemy, as its script or its leaving the play area does: frees it
// unless its death mode keeps it, takes it out of its boss slot, fades out
// its orbits, and ends its callbacks and threads.
void Enemy_Despawn(ENEMY *enemy);

// Kills every active enemy of side but the bosses and the undying ones and
// starts its death subroutine. Each grazeable enemy, and every sixth box
// of its trail, pops a bonus that starts at 2000 and grows by 30 up to
// max_bonus, yellow from max_bonus. Returns start plus the bonuses.
int32_t EnemyPool_ClearForBonus(SIDE_ID side, int32_t max_bonus, int32_t start);
