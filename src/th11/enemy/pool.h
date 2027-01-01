#pragma once

#include "th11/anm.h"
#include "th11/bullet_pool.h"
#include "th11/enemy/ecl/vm.h"
#include "th11/enemy/ripple.h"
#include "th11/player/shots.h"

// Runs the enemies: spawns them from the subroutines of the stage's ECL
// files (ecl/file.h), moves them and runs their scripts (ecl/vm.h). Each
// enemy serves its script's opcodes through its own host (ecl/host.h).

#define ENEMY_SPRITE_COUNT 10
// Counts the sprites that follow the enemy.
#define ENEMY_FOLLOWING_SPRITE_COUNT 8
#define ENEMY_VAR_COUNT 4
#define ENEMY_FLOAT_VAR_COUNT 8
#define ENEMY_BOSS_COUNT 8
// Counts the item types that drop, by ITEM_TYPE.
#define ENEMY_DROP_COUNT 12
#define ENEMY_INTERRUPT_COUNT 8
#define ENEMY_POOL_VAR_COUNT 3
#define ENEMY_SHOOTER_COUNT 8

// Names the bits of ENEMY's flags, which the scripts set and clear as a
// word.
typedef enum : uint32_t {
    // Keeps the player's shots from hitting it.
    ENEMY_FLAG_NO_HIT = 0x1,
    // Keeps it from touching the player.
    ENEMY_FLAG_NO_CONTACT = 0x2,
    // Keeps a seen enemy alive when it leaves the play area sideways.
    ENEMY_FLAG_RETAIN_X = 0x4,
    // Keeps a seen enemy alive when it leaves the play area at the top or
    // the bottom.
    ENEMY_FLAG_RETAIN_Y = 0x8,
    // Lets shots hit it without lowering its life.
    ENEMY_FLAG_INVINCIBLE = 0x10,
    // Takes it out of play: no hits, no contact and no homing shots.
    ENEMY_FLAG_INTANGIBLE = 0x20,
    // Keeps it alive at 0 life or below.
    ENEMY_FLAG_NO_DEATH = 0x80,
    // Lets EnemyPool_KillAll take it all the same.
    ENEMY_FLAG_SWEPT = 0x100,
    // Grazes the player on contact.
    ENEMY_FLAG_GRAZE = 0x200,
    // Keeps it from EnemyPool_KillAll; nothing else reads this bit.
    ENEMY_FLAG_MARKED = 0x400,
    // Lets a bomb's clear take its life (EnemyPool_ClearCircle).
    ENEMY_FLAG_CANCELLABLE = 0x800,
    // Marks an enemy that has been in the play area.
    ENEMY_FLAG_SEEN = 0x1000,
    // Keeps the enemy within limit_center and limit_size.
    ENEMY_FLAG_LIMITED = 0x2000,
    // Marks an enemy that has run this frame.
    ENEMY_FLAG_TICKED = 0x4000,
    // Mirrors the angles that its move instructions set, left to right.
    ENEMY_FLAG_MIRRORED = 0x8000,
    // Turns its main sprite to its movement.
    ENEMY_FLAG_FACES = 0x10000,
    // Marks an enemy that the player's shots hit this frame.
    ENEMY_FLAG_HIT = 0x20000,
    // Keeps it from EnemyPool_KillAll as ENEMY_FLAG_MARKED does. The
    // scripts set the two bits apart.
    ENEMY_FLAG_SPARED = 0x40000,
    // Marks an enemy that holds a boss slot (boss_index).
    ENEMY_FLAG_BOSS = 0x80000,
    // Marks that the last spell ended on its timer.
    ENEMY_FLAG_TIMED_OUT = 0x100000,
    // Makes the enemy leave the list at its next update.
    ENEMY_FLAG_REMOVED = 0x200000,
    // Places the enemy in the stage's 3D space, not on the scrolled play
    // area. It follows the stage camera's scroll step.
    ENEMY_FLAG_UNSCROLLED = 0x400000,
    // Keeps the player's homing shots off it.
    ENEMY_FLAG_UNTARGETED = 0x800000,
    // Swaps sprite 0 to covered_script while a bomb runs, and takes no hits
    // then.
    ENEMY_FLAG_COVERABLE = 0x1000000,
    // Marks an enemy with covered_script on.
    ENEMY_FLAG_COVERED = 0x2000000,
    // Marks a boss or an enemy spawned with 1000 life or more. Hits on it
    // sound and flash differently as its life runs low.
    ENEMY_FLAG_STRONG = 0x4000000,
    // Tints sprite 0 purple every fourth frame.
    ENEMY_FLAG_PURPLE_FLASH = 0x8000000,
} ENEMY_FLAG;

// Names the bits of ENEMY_MOTION's flags.
typedef enum : uint32_t {
    // Moves on a circle around velocity, which holds the centre.
    ENEMY_MOTION_ORBIT = 0x1,
    // Turns the orbit into an ellipse of tilt and ellipse_ratio.
    ENEMY_MOTION_ELLIPSE = 0x2,
} ENEMY_MOTION_FLAG;

// Holds one of the motions that add up to where an enemy is: a velocity
// that speed and angle set, or an orbit at radius around a centre, with
// speed then the angle's turn per frame.
typedef struct {
    VEC3 pos;
    // Holds the orbit's centre while ENEMY_MOTION_ORBIT is set.
    VEC3 velocity;
    float speed;
    float angle;
    float radius;
    float radius_step;
    // Holds the angle that the ellipse is turned by.
    float tilt;
    // Scales the orbit along the direction of tilt.
    float ellipse_ratio;
    // Holds ENEMY_MOTION_FLAG bits.
    uint32_t flags;
} ENEMY_MOTION;

// Eases two values from start to goal over end_time frames, with an
// ANM_EASE mode; end_time is 0 while it does not run.
typedef struct {
    VEC2 start;
    VEC2 goal;
    // Holds the start tangent of ANM_EASE_HERMITE.
    VEC2 control;
    // Holds the end tangent of ANM_EASE_HERMITE and the running velocity of
    // ANM_EASE_ACCELERATE.
    VEC2 velocity;
    FRAME_TIMER timer;
    int32_t end_time;
    int32_t mode;
} ENEMY_PAIR;

// Indexes ENEMY's pairs, which ease two values of its abs or rel motion.
typedef enum {
    // Eases the angle and speed.
    ENEMY_PAIR_ABS_HEADING,
    ENEMY_PAIR_REL_HEADING,
    // Eases the radius and its step.
    ENEMY_PAIR_ABS_ORBIT,
    ENEMY_PAIR_REL_ORBIT,
    // Holds the ellipse moves that the scripts start. They never step.
    ENEMY_PAIR_ABS_ELLIPSE,
    ENEMY_PAIR_REL_ELLIPSE,
    ENEMY_PAIR_COUNT,
} ENEMY_PAIR_INDEX;

// Holds what an enemy drops: main thrown up, then counts[type] items of
// each type scattered around the enemy on an ellipse of spread.
typedef struct {
    // Holds an ITEM_TYPE, 0 or below for none.
    int32_t main;
    int32_t counts[ENEMY_DROP_COUNT];
    VEC2 spread;
} ENEMY_DROPS;

// Holds an interrupt of a boss's script: once the life falls to life, or
// once the timer reaches time, the script starts over at life_sub or
// time_sub with the life set to life.
typedef struct {
    // Holds -1 once it ran, or for none.
    int32_t life;
    // Counts frames, 0 or below for none.
    int32_t time;
    int32_t life_sub;
    int32_t time_sub;
} ENEMY_INTERRUPT;

typedef struct ENEMY_POOL ENEMY_POOL;
typedef struct ENEMY ENEMY;

// The scripts install the three hooks below from the tables of
// enemy/callbacks.h, with the ECL hook opcodes.

// Runs after the script of enemy each frame. Returns true to delete it.
typedef bool (*ENEMY_UPDATE_HOOK)(ENEMY *enemy);

// Returns the damage that enemy takes this frame. The hook may also
// reshape the enemy's sprites, as the arc hook widens sprite 0.
typedef int32_t (*ENEMY_DAMAGE_HOOK)(ENEMY *enemy);

// Tests enemy against the player and hits the player.
typedef void (*ENEMY_CONTACT_HOOK)(ENEMY *enemy);

typedef struct ENEMY {
    // Links the enemies in spawn order.
    struct ENEMY *next;
    struct ENEMY *previous;
    ENEMY_POOL *pool;
    ECL_SCRIPT script;
    // Serves the script's opcodes, with this enemy as its context.
    ECL_HOST host;
    // Holds final of the last frame.
    ENEMY_MOTION prev;
    // Holds where the enemy is drawn and hit: abs plus rel, which the
    // scripts move.
    ENEMY_MOTION final;
    ENEMY_MOTION abs;
    ENEMY_MOTION rel;
    // Eases the position of abs or rel; end_time is 0 while it does not
    // run. A running path moves its motion in place of the heading.
    ANM_INTERP_FLOAT abs_path;
    ANM_INTERP_FLOAT rel_path;
    // Holds the eases that ENEMY_PAIR_INDEX names.
    ENEMY_PAIR pairs[ENEMY_PAIR_COUNT];
    ANM_ID sprites[ENEMY_SPRITE_COUNT];
    // Names the file of ecl/file.h that sprites start from.
    int32_t anm_file;
    // Names sprite 0's file.
    int32_t main_file;
    // Names sprite 0's script.
    int32_t main_script;
    // Names the first of sprite 0's turning scripts.
    int32_t facing_script;
    // Holds -1 left, 0 still or 1 right.
    int32_t facing;
    // Names the script that sprite 0 swaps to as a bomb starts, while
    // ENEMY_FLAG_COVERABLE is set.
    int32_t covered_script;
    // Names the script that sprite 0 swaps back to as the bomb stops.
    int32_t uncovered_script;
    // Holds sprite 0's size, for leaving the play area.
    VEC2 visible_size;
    // Holds the size that the player's shots hit.
    VEC2 hit_size;
    // Holds the size that touches the player.
    VEC2 contact_size;
    // Holds the I variables (ecl/vars.h), copied from the spawner.
    int32_t int_vars[ENEMY_VAR_COUNT];
    // Holds the F variables, copied from the spawner.
    float float_vars[ENEMY_FLOAT_VAR_COUNT];
    // Counts the enemy's frames.
    FRAME_TIMER timer;
    // Keeps the enemy from damage while above 0.
    FRAME_TIMER invulnerable_timer;
    // Keeps the enemy from touching the player while above 0.
    FRAME_TIMER contact_timer;
    VEC2 limit_center;
    VEC2 limit_size;
    int32_t life;
    int32_t max_life;
    // Holds the life left above the first bound interrupt's, as the last
    // check of the interrupts found it.
    int32_t life_to_interrupt;
    // Holds the first bound interrupt's life, from which scaled damage
    // counts.
    int32_t life_baseline;
    // Holds the life in sevenths while scaled_damage is set.
    int32_t scaled_life;
    // Makes damage count against scaled_life during a spell. The life then
    // falls by a seventh of the damage above life_baseline.
    bool scaled_damage;
    int32_t score;
    ENEMY_DROPS drops;
    // Names the sound that its death plays, -1 for none.
    int32_t death_sound;
    // Names the ecl/file.h ANM file of its death effect.
    int32_t death_file;
    // Names the script of its death effect, -1 for none.
    int32_t death_script;
    // Counts the frames until a hit flashes and sounds again.
    int32_t flash_frames;
    // Names the group that EnemyPool_KillGroup matches.
    int32_t group;
    // Offsets the layers of the sprites that its scripts start.
    int32_t layer_base;
    // Fires only at a player this far away or further, squared; 0 for any.
    float shot_range_squared;
    // Holds the patterns its scripts set up and fire (ecl/shots.c).
    BULLET_SHOOTER shooters[ENEMY_SHOOTER_COUNT];
    // Offsets each shooter's fire from final.pos.
    VEC2 shot_offsets[ENEMY_SHOOTER_COUNT];
    // Places each shooter's fire at shot_offsets plus this point instead,
    // while its shot_origin_set is true.
    VEC2 shot_origins[ENEMY_SHOOTER_COUNT];
    // Marks the shooters whose shot_origins hold a point.
    bool shot_origin_set[ENEMY_SHOOTER_COUNT];
    // Holds ENEMY_FLAG bits.
    uint32_t flags;
    // Names the boss slot it holds while ENEMY_FLAG_BOSS is set.
    int32_t boss_index;
    // Holds the interrupts. Only the first bound one checks the life, and
    // the first bound one with a time the timer.
    ENEMY_INTERRUPT interrupts[ENEMY_INTERRUPT_COUNT];
    // Holds where the player's homing shots aim at it.
    PLAYER_TARGET target;
    // Holds the ripple that its script starts (ecl/self.c).
    ENEMY_RIPPLE ripple;
    // Runs after the script each frame, or nullptr for nothing.
    ENEMY_UPDATE_HOOK update_hook;
    // Samples the damage in place of hit_size, or nullptr.
    ENEMY_DAMAGE_HOOK damage_hook;
    // Touches the player in place of contact_size, or nullptr.
    ENEMY_CONTACT_HOOK contact_hook;
} ENEMY;

// Holds what a spawn gives the new enemy.
typedef struct {
    // Places its absolute motion.
    VEC3 pos;
    int32_t life;
    int32_t score;
    // Holds the main drop, an ITEM_TYPE.
    int32_t item;
    bool mirrored;
    // Sets ENEMY_FLAG_UNSCROLLED.
    bool unscrolled;
    int32_t int_vars[ENEMY_VAR_COUNT];
    float float_vars[ENEMY_FLOAT_VAR_COUNT];
} ENEMY_SPAWN;

struct ENEMY_POOL {
    ENEMY *first;
    ENEMY *last;
    int32_t count;
    // Counts every spawn since the last reset.
    int32_t spawned;
    // Holds the bosses that ECL sets; nullptr for none.
    ENEMY *bosses[ENEMY_BOSS_COUNT];
    // Holds the G variables (ecl/vars.h), which every enemy shares. G0
    // also counts the deaths (EnemyPool_CountDeath) and G1 the bombs
    // (EnemyPool_CountBomb).
    int32_t int_vars[ENEMY_POOL_VAR_COUNT];
    FRAME_TIMER frames;
    // Holds whether the boss gauge, name and timer are hidden, as the
    // scripts last set with ECL_OP_HIDE_BOSS_GAUGE. Setting a boss clears
    // it.
    bool boss_gauge_hidden;
};

extern const ENEMY_POOL *const g_EnemyPool;

// Loads the ECL files of stage (EnemyEcl_Load) and adds the update
// element (priority 18) and the draw element (priority 20), both disabled.
// Fails when they do not load, leaving nothing added.
RESULT EnemyPool_Register(int32_t stage);

// Removes the elements; the removal frees the enemies, their sprites and
// the ECL files.
void EnemyPool_Remove(void);

// Turns the update and draw elements on or off.
void EnemyPool_SetEnabled(bool enabled);

// Frees every enemy and counts the spawns from 0 again, unloads the
// listed ANM files and turns the elements on.
void EnemyPool_Reset(void);

// Returns the targets that homing shots aim at, or nullptr when no enemy
// is live. Each target links to the next live enemy's, in spawn order.
// The list holds only until the next spawn or kill.
const PLAYER_TARGET *EnemyPool_GetTargets(void);

// Spawns an enemy at the end of the list, running subroutine sub at the
// rank bit of the difficulty, and runs its first frame at once. Returns
// the enemy.
ENEMY *EnemyPool_Spawn(const ENEMY_SPAWN *spawn, int32_t sub);

// Makes enemy, or nullptr for none, the boss at index.
void EnemyPool_AssignBoss(int32_t index, ENEMY *enemy);

// Kills every enemy with its death effect, but no sound or drops: each
// leaves the list at its next update. Bosses, and enemies whose flags
// protect them, stay unless ENEMY_FLAG_SWEPT is set.
void EnemyPool_KillAll(void);

// Kills the enemies of group as EnemyPool_KillAll does.
void EnemyPool_KillGroup(int32_t group);

// Takes a clear's worth of life from each ENEMY_FLAG_CANCELLABLE enemy
// near the circle. One inside the play area drops a cancel item when items
// is set.
void EnemyPool_ClearCircle(VEC3 pos, float radius, bool items);

// Clears as EnemyPool_ClearCircle does, and each cleared enemy inside the
// play area fires a player retaliation shot back along its heading.
void EnemyPool_ClearCircleWithRetaliation(VEC3 pos, float radius, bool items);

// Clears as EnemyPool_ClearCircle does, the enemies above pos and within
// half_width of it across.
void EnemyPool_ClearBand(VEC3 pos, float half_width, bool items);

// Adds one to the bomb count in G1.
void EnemyPool_CountBomb(void);

// Adds one to the death count in G0 and clears G2, which withholds the
// current boss attack's reward.
void EnemyPool_CountDeath(void);

// Shows or hides sprite slot of enemy, and the children of its VM unless
// that VM is a child itself.
void Enemy_ShowSprite(ENEMY *enemy, int32_t slot, bool shown);

// Shows or hides every sprite of enemy as Enemy_ShowSprite does.
void Enemy_ShowSprites(ENEMY *enemy, bool shown);

// Drops the items of enemy at its position: its main drop thrown up, then
// the counted ones scattered, and clears them.
void Enemy_DropItems(ENEMY *enemy);

// Takes damage off the life of enemy, or off its scaled life while
// scaled_damage is set.
void Enemy_Damage(ENEMY *enemy, int32_t damage);

// Returns the damage that the player's shots and bomb deal this frame to
// the box of size centered on pos.
int32_t Enemy_SampleDamage(VEC3 pos, VEC2 size);

// Rebuilds the final position from abs and rel after a script moved them,
// keeping a limited enemy within its limit.
void Enemy_UpdatePosition(ENEMY *enemy);

// Places an orbit's position around its centre, then rounds the x and y of
// motion's position down to hundredths.
void Enemy_PlaceMotion(ENEMY_MOTION *motion);
