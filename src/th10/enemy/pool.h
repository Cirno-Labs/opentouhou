#pragma once

#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/frame_timer.h"
#include "th10/player.h"

#include "core/math/vec.h"

#include <stdint.h>

// Runs the enemies: spawns them from the subroutines of the stage's ECL
// files (ecl/file.h), moves them, runs their scripts (ecl/vm.h) and
// removes them.

#define ENEMY_SPRITE_COUNT 10
#define ENEMY_FOLLOWING_SPRITE_COUNT 8 // the sprites that follow the enemy
#define ENEMY_VAR_COUNT 4
#define ENEMY_BOSS_COUNT 8
#define ENEMY_DROP_COUNT 12 // the item types that drop, by ITEM_TYPE
#define ENEMY_SHOOTER_COUNT 8
#define ENEMY_INTERRUPT_COUNT 8

// Names the bits of ENEMY's flags, which the scripts set and clear as a
// word.
typedef enum {
    ENEMY_FLAG_NO_HIT = 0x1,
    ENEMY_FLAG_NO_CONTACT = 0x2,
    ENEMY_FLAG_KEEP_OFFSCREEN = 0x4,
    ENEMY_FLAG_NO_DAMAGE = 0x8,
    ENEMY_FLAG_INTANGIBLE = 0x10,
    ENEMY_FLAG_INVINCIBLE = 0x40,
    ENEMY_FLAG_SWEPT = 0x80, // EnemyPool_KillAll takes it all the same
    ENEMY_FLAG_SEEN = 0x100, // has been in the play area
    ENEMY_FLAG_LIMITED = 0x200, // kept within limit
    ENEMY_FLAG_TICKED = 0x400, // has run this frame
    ENEMY_FLAG_MIRRORED = 0x800,
    ENEMY_FLAG_FACES = 0x1000, // turns its main sprite to its movement
    ENEMY_FLAG_HIT = 0x2000,
    ENEMY_FLAG_SPARED = 0x4000, // EnemyPool_KillAll leaves it
    ENEMY_FLAG_BOSS = 0x8000,
    ENEMY_FLAG_TIMED_OUT = 0x10000, // the last spell ended on its timer
    ENEMY_FLAG_REMOVED = 0x20000, // leaves the list at its next update
    // Lives in the stage's 3D space, not on the scrolled play area: it gets
    // no screen offset, follows the stage camera's scroll step, and the
    // enemies it spawns start where its position projects to.
    ENEMY_FLAG_UNSCROLLED = 0x40000,
    ENEMY_FLAG_UNTARGETED = 0x80000, // no homing shot aims at it
    // Takes covered_script and no hits while a bomb runs (see
    // covered_script).
    ENEMY_FLAG_COVERABLE = 0x100000,
    ENEMY_FLAG_COVERED = 0x200000, // has covered_script on
} ENEMY_FLAG;

// Holds one of the motions that add up to where an enemy is: a velocity
// that speed and angle set, or an orbit at radius around a centre, with
// speed then the angle's turn per frame.
typedef struct {
    VEC3 pos;
    VEC3 velocity; // the orbit's centre while orbit is set
    float speed;
    float angle;
    float radius;
    float radius_step;
    bool orbit;
} ENEMY_MOTION;

// Holds what an enemy drops: main thrown up, then counts[type] items of
// each type scattered around the enemy on an ellipse of spread.
typedef struct {
    int32_t main; // an ITEM_TYPE, 0 or below for none
    int32_t counts[ENEMY_DROP_COUNT];
    VEC2 spread;
} ENEMY_DROPS;

// Holds an interrupt of a boss's script: once the life falls to life, or
// once the timer reaches time, the script starts over at life_sub or
// time_sub with the life set to life.
typedef struct {
    int32_t life; // -1 once it ran, or for none
    int32_t time; // in frames, 0 or below for none
    int32_t life_sub;
    int32_t time_sub;
} ENEMY_INTERRUPT;

typedef struct ENEMY {
    struct ENEMY *next; // in spawn order
    ECL_SCRIPT script;

    // final is where the enemy is drawn and hit: abs plus rel, which the
    // scripts move; prev is final of the last frame.
    ENEMY_MOTION prev;
    ENEMY_MOTION final;
    ENEMY_MOTION abs;
    ENEMY_MOTION rel;
    // Ease the angle and speed (heading), the radius and its step (orbit)
    // or the position (path) of abs and rel; end_time is 0 while one does
    // not run. A running path moves its motion in place of the heading.
    ANM_INTERP_FLOAT abs_heading;
    ANM_INTERP_FLOAT abs_orbit;
    ANM_INTERP_FLOAT abs_path;
    ANM_INTERP_FLOAT rel_heading;
    ANM_INTERP_FLOAT rel_orbit;
    ANM_INTERP_FLOAT rel_path;

    ANM_ID sprites[ENEMY_SPRITE_COUNT];
    int32_t anm_file; // the file of ecl/file.h that sprites start from
    int32_t main_file; // sprite 0's file and script
    int32_t main_script;
    int32_t facing_script; // the first of sprite 0's turning scripts
    int32_t facing; // -1 left, 0 still, 1 right
    // The scripts that sprite 0 swaps to as a bomb starts and back to as it
    // stops, while ENEMY_FLAG_COVERABLE is set. The swap also makes them
    // the first of the turning scripts.
    int32_t covered_script;
    int32_t uncovered_script;
    VEC2 visible_size; // sprite 0's, for leaving the play area
    VEC2 hit_size; // against the player's shots
    VEC2 contact_size; // against the player

    // The I and F variables (ecl/vars.h), copied from the spawner.
    int32_t int_vars[ENEMY_VAR_COUNT];
    float float_vars[ENEMY_VAR_COUNT];

    FRAME_TIMER timer; // counts the enemy's frames
    FRAME_TIMER invulnerable_timer; // takes no damage while above 0
    FRAME_TIMER contact_timer; // touches no player while above 0
    VEC2 limit_center;
    VEC2 limit_size;

    int32_t life;
    int32_t max_life;
    int32_t score; // in points
    ENEMY_DROPS drops;
    // The sound and the effect of the ecl/file.h ANM file that its death
    // plays, -1 for none.
    int32_t death_sound;
    int32_t death_file;
    int32_t death_script;
    int32_t flash_frames; // the frames until a hit flashes and sounds again
    uint32_t flags; // ENEMY_FLAG
    int32_t boss_index; // the boss slot it holds while ENEMY_FLAG_BOSS
    // The life left above the first bound interrupt's, as the last check
    // of the interrupts found it.
    int32_t life_to_interrupt;
    // Only the first bound one checks the life, and the first bound one
    // with a time the timer.
    ENEMY_INTERRUPT interrupts[ENEMY_INTERRUPT_COUNT];
    // The patterns its scripts set up and fire, each from final.pos plus
    // its offset.
    BULLET_SHOOTER shooters[ENEMY_SHOOTER_COUNT];
    VEC2 shot_offsets[ENEMY_SHOOTER_COUNT];
    // Fires only at a player this far away or further, squared; 0 for any.
    float shot_range_squared;
    PLAYER_TARGET target; // where the player's homing shots aim at it
} ENEMY;

// Holds what a spawn gives the new enemy.
typedef struct {
    VEC3 pos; // of its absolute motion
    int32_t life;
    int32_t score;
    int32_t item; // the main drop, an ITEM_TYPE
    bool mirrored;
    bool unscrolled; // sets ENEMY_FLAG_UNSCROLLED
    int32_t int_vars[ENEMY_VAR_COUNT];
    float float_vars[ENEMY_VAR_COUNT];
} ENEMY_SPAWN;

typedef struct {
    ENEMY *first;
    ENEMY *last;
    int32_t count;
    int32_t spawned; // counts every spawn
    ENEMY *bosses[ENEMY_BOSS_COUNT]; // set by ECL; nullptr for none
    FRAME_TIMER frames; // counts the updates
} ENEMY_POOL;

extern const ENEMY_POOL *const g_EnemyPool;

// Loads the ECL files of stage (EnemyEcl_Load) and adds the update
// element (priority 18), with no enemies. It adds no draw element: the
// enemies' sprites draw in the layers of the ANM lists.
RESULT EnemyPool_Register(int32_t stage);

// Removes the element; its removal frees the enemies, their sprites and
// the ECL files.
void EnemyPool_Remove(void);

// Frees every enemy and counts the spawns from 0 again, and marks the VMs
// that run scripts of ANM slots 9 to 12 for removal.
void EnemyPool_Reset(void);

// Spawns an enemy at the end of the list, running subroutine sub at the
// rank bit of the difficulty, and runs its first frame at once: the update
// that comes to it next skips it. Returns the enemy.
ENEMY *EnemyPool_Spawn(const ENEMY_SPAWN *spawn, int32_t sub);

// Makes enemy, or nullptr for none, the boss at index. Boss 0 shows on the
// interface.
void EnemyPool_AssignBoss(int32_t index, ENEMY *enemy);

// Kills every enemy with its death effect, but no sound or drops: each
// leaves the list at its next update. Intangible, invincible and spared
// enemies and bosses live on unless swept. Then counts a frame of the
// pool's, as an update does.
void EnemyPool_KillAll(void);

// Shows or hides sprite slot of enemy, and the children of its VM unless
// that VM is a child itself.
void Enemy_ShowSprite(ENEMY *enemy, int32_t slot, bool shown);

// Shows or hides every sprite of enemy as Enemy_ShowSprite does.
void Enemy_ShowSprites(ENEMY *enemy, bool shown);

// Drops the items of enemy at its position: its main drop thrown up, then
// the counted ones scattered, and clears them.
void Enemy_DropItems(ENEMY *enemy);
