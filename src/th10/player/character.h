#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"
#include "th10/player/shot_type.h"
#include "th10/player/shots.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the player: its movement in hundredths of a pixel, focus, bombs,
// death, its items and the window to bomb after a hit, respawn,
// invulnerability and the circles that damage enemies.

// Holds the character's ANM file: pl00.anm for Reimu, pl01.anm for Marisa.
#define PLAYER_ANM_SLOT 8
#define PLAYER_DAMAGE_SOURCE_COUNT 32
// Counts the positions the player moved to, newest first.
#define PLAYER_HISTORY_COUNT 33

// The points of an option that a replay keeps, in its record's order.
typedef enum {
    PLAYER_OPTION_TARGET,
    PLAYER_OPTION_POS,
    PLAYER_OPTION_OFFSET,
    PLAYER_OPTION_OFFSET_FOCUSED,
    PLAYER_OPTION_POINTS,
} PLAYER_OPTION_POINT;

typedef enum {
    // Flies in from the bottom for 60 frames, clearing the bullets and
    // lasers around where it died, then all of them.
    PLAYER_RESPAWNING = 0,
    PLAYER_ALIVE = 1,
    PLAYER_DYING = 2, // respawns after 30 frames
    // Holds 8 frames after a hit, in which a bomb would save the player.
    PLAYER_HIT = 4,
} PLAYER_STATE;

// Tells what a box touched in Player_CheckHit and Player_CheckLaserHit.
typedef enum {
    PLAYER_CONTACT_NONE = 0,
    PLAYER_CONTACT_HIT = 1, // the hitbox
    PLAYER_CONTACT_GRAZE = 2, // within 24 of the player's position
} PLAYER_CONTACT;

// Holds a circle that damages enemies: it grows by radius_growth a frame
// and ends as lifetime counts down to 0.
typedef struct {
    float radius;
    float radius_growth;
    VEC3 pos;
    FRAME_TIMER lifetime;
    int32_t damage; // dealt on each frame but those of interval
    int32_t damage_dealt;
    int32_t damage_limit; // past it, damage drops to 0
    int32_t interval;
    bool active;
} PLAYER_DAMAGE_SOURCE;

// Holds a box as its corners.
typedef struct {
    VEC3 min;
    VEC3 max;
} PLAYER_BOX;

struct PLAYER {
    ANM_VM vm;
    VEC3 pos;
    PLAYER_POINT fixed_pos; // pos in hundredths, which moves
    // Hold the shot type's speeds, in hundredths a frame.
    struct {
        int32_t unfocused;
        int32_t focused;
        int32_t diagonal;
        int32_t diagonal_focused;
    } speed;
    PLAYER_POINT velocity; // the step of the last frame, at the game speed
    PLAYER_POINT last_step; // the step of the last frame, at full speed
    // 0 still, 1 up, 2 down, 3 left, 4 right, then up left, up right, down
    // left and down right.
    int32_t direction;
    PLAYER_STATE state;
    bool focused;
    VEC3 death_pos;

    // Hold the boxes that enemy bullets and items test, from the sizes of
    // the character. The sizes are half sizes.
    struct {
        VEC3 hitbox_size;
        VEC3 collect_size;
        VEC3 attract_size;
        PLAYER_BOX hitbox;
        PLAYER_BOX collect; // pos +- collect_size / 2
        PLAYER_BOX attract_focused; // pos +- attract_size
        PLAYER_BOX attract; // pos +- collect_size
    } box;
    float item_speed; // of the items that fly to the player

    // Counts the fire cycle, -1 while it stops.
    FRAME_TIMER fire_timer;
    FRAME_TIMER state_timer; // since the state began
    FRAME_TIMER focus_timer; // since the stage began
    // Counts down the invulnerable frames.
    FRAME_TIMER invulnerable_timer;

    PLAYER_BULLET bullets[PLAYER_BULLET_COUNT];
    bool laser_active[PLAYER_LASER_COUNT]; // per firing point
    ANM_ID focus_vm; // the hitbox marker of bullet.anm, while focused

    PLAYER_OPTION options[PLAYER_OPTION_COUNT];
    int32_t option_count;
    // Holds the percentage of the way the options ease each frame: 30, or
    // for Marisa C 0 while focused, then one more each frame up to 30.
    int32_t option_ease;
    // Is the target of the homing shots as they fire, which the enemy
    // update sets.
    const PLAYER_TARGET *homing_target;

    PLAYER_DAMAGE_SOURCE damage_sources[PLAYER_DAMAGE_SOURCE_COUNT];
    PLAYER_POINT history[PLAYER_HISTORY_COUNT];
    // Set once a death left no life: the player stays dying, gameplay
    // freezes, and the next calc leaves a replay or opens the game over.
    bool out_of_lives;

    SHOT_TYPE shot_type; // of the run's character and shot type
};

// Holds what a replay keeps of the player for a stage start: its place,
// its position history, its focus and the points of each option, by
// PLAYER_OPTION_POINT and then by option.
typedef struct {
    PLAYER_POINT pos;
    PLAYER_POINT history[PLAYER_HISTORY_COUNT];
    PLAYER_POINT options[PLAYER_OPTION_POINTS][PLAYER_OPTION_COUNT];
    bool focused;
} PLAYER_SNAPSHOT;

extern const PLAYER *const g_Player;

// Clears the player, as Player_Register does first.
void Player_Reset(void);

// Loads the character's ANM file and the shot type of the run, adds the
// update element (calc priority 16) and the draw element (draw priority
// 22), and places the player at the bottom of the play area, alive, with
// the options of its power. Fails when a file does not load.
RESULT Player_Register(void);

// Starts the player on a next stage, as the original's stage start does:
// the player keeps its place, its power and its options, comes back alive,
// sets its timers back but for the invulnerability, and drops the hitbox
// marker.
void Player_StartStage(void);

// Runs the player's sprite for one frame and nothing else, as the
// original's calc that ends a stage runs it before the next stage loads.
void Player_StepSprite(void);

// Keeps the player's state in snapshot, as a recording does at a stage
// start.
void Player_TakeSnapshot(PLAYER_SNAPSHOT *snapshot);

// Puts the player back to snapshot, as a replay does at a stage start
// (0x0042A450): moves it there, refreshes its options from the power and
// places them, Marisa C's focused place on its target, then starts the
// player on the stage again.
void Player_RestoreSnapshot(const PLAYER_SNAPSHOT *snapshot);

// Removes both elements and the focus marker, and frees the shot type and
// the ANM file, which ends the VMs of the bullets and the options.
void Player_Remove(void);

// Runs the player for one frame: its state, then its damage sources, its
// invulnerability, its sprite and boxes, its timers, the rank that rises
// every 60 frames, the fire cycle and the bullets.
void Player_Update(void);

// Tests the box of size centered on pos, an enemy bullet. Returns
// PLAYER_CONTACT_HIT when it touches the hitbox and the player can be hit
// (respawning or alive), which hits the player unless it is invulnerable;
// else PLAYER_CONTACT_GRAZE when it is within 24 of the player's position,
// else PLAYER_CONTACT_NONE.
PLAYER_CONTACT Player_CheckHit(VEC3 pos, VEC3 size);

// Tests a laser band width wide, length long from origin along angle, as
// Player_CheckHit does, but grazes within 1.5 widths of its middle line and
// returns PLAYER_CONTACT_NONE, not a hit, while the player is invulnerable.
PLAYER_CONTACT Player_CheckLaserHit(
    VEC3 origin, float angle, float width, float length);

// Returns Player_CalcShotDamage for the player.
int32_t Player_CalcDamage(VEC3 pos, VEC3 size);

// Returns the angle from pos to the player, or pi / 2 when they coincide.
float Player_GetAngleFrom(VEC3 pos);

// Gives the player the options of the session's power, after an item
// changed it.
void Player_RefreshPower(void);

// Sets the target that the homing shots take as they fire, or clears it.
void Player_SetHomingTarget(const PLAYER_TARGET *target);

// Drops target, which is to be freed: it is no longer the homing target,
// and the bullets that steer to it fly on without one.
void Player_DropTarget(const PLAYER_TARGET *target);

// Starts a damage source of player at pos: a circle of radius, growing by
// growth, dealing damage for frames. Returns it, or nullptr when all 32
// are in use.
PLAYER_DAMAGE_SOURCE *Player_AddDamageSource(
    PLAYER *player, VEC3 pos, float radius, float growth, int32_t frames,
    int32_t damage);
