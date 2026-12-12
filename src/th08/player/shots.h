#pragma once

#include "th08/anm.h"
#include "th08/player/shot_type.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Fires, moves, hits and draws the shots of the player (player/character.h)
// from the shot types of its character, and runs the options they fire from.

typedef struct PLAYER PLAYER;

#define PLAYER_BULLET_COUNT 0x80
#define PLAYER_LASER_COUNT 3
#define PLAYER_TRAIL_COUNT 32 // a trail laser draws every other point
#define PLAYER_OPTION_COUNT 4

typedef enum {
    PLAYER_BULLET_FREE = 0,
    PLAYER_BULLET_FLYING = 1,
    PLAYER_BULLET_HIT = 2, // freed when the hit script ends
} PLAYER_BULLET_STATE;

typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 trail[PLAYER_TRAIL_COUNT]; // newest first
    VEC3 size;
    // A laser keeps its horizontal offset in z, which later shots in the
    // slot keep.
    VEC3 velocity;
    float speed;
    float angle;
    TIMER timer;
    int16_t damage;
    PLAYER_BULLET_STATE state;
    SHOT_KIND kind;
    // Starts as the move of its shot; a trail laser that lets go of its
    // laser flies on as SHOT_MOVE_NONE.
    SHOT_MOVE move;
    // Hold the laser of a laser or trail laser: its entry of lasers and
    // its option from 1.
    int16_t laser;
    int16_t option;
    int16_t trail_length; // the trail points that a trail laser uses
    bool red; // fired from a side shot at SESSION_GAUGE_HIGH1
    const SHOT *shot; // the shot fired into the bullet
} PLAYER_BULLET;

// Holds a laser: the frames left, its bullet while one flies, and the shot
// that fired it.
typedef struct {
    TIMER timer;
    PLAYER_BULLET *bullet;
    const SHOT *shot;
} PLAYER_LASER;

typedef enum {
    PLAYER_OPTION_OFF = 0,
    PLAYER_OPTION_STARTING = 1, // starts its script on the next update
    PLAYER_OPTION_RUNNING = 2,
    PLAYER_OPTION_LEAVING = 3, // fades for 16 frames, then turns off
} PLAYER_OPTION_STATE;

// Names how an option moves, by the update callbacks of the original.
typedef enum {
    PLAYER_OPTION_NONE = 0,
    // Hovers 96 above the player, at least at y 32, turning its sprite the
    // way it drifts.
    PLAYER_OPTION_HOMING = 1,
    // Sits 32 above the player, and stays put during a bomb.
    PLAYER_OPTION_FRONT = 2,
    // Circles, radius 8, a point beside the player taken as it starts.
    PLAYER_OPTION_CIRCLING = 3,
    // Circles as PLAYER_OPTION_CIRCLING, its point easing after the player
    // while unfocused, tinted cyan then and red focused.
    PLAYER_OPTION_FOLLOWING_CIRCLING = 4,
    // Circles, radius 8, a point easing after the oldest position of the
    // player, and turns its angle to the way the player moves.
    PLAYER_OPTION_TRAILING = 5,
    // Is PLAYER_OPTION_TRAILING, tinted red and keeping its angle while
    // focused.
    PLAYER_OPTION_TINTED_TRAILING = 6,
    // Circles, radius 6, a point easing to 32 beside the player.
    PLAYER_OPTION_SWIRL = 7,
} PLAYER_OPTION_KIND;

// Holds an option, which the shots of its index fire from.
typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 center; // the point that it circles
    VEC3 velocity;
    PLAYER_OPTION_STATE state;
    // Turns a homing option's sprite: 0 still, 1 drifting left, 2 right,
    // 3 chasing the homing enemy.
    int32_t facing;
    int32_t index; // among the options
    float orbit_angle;
    float angle; // that SHOT_FIRE_OPTION_AIMED fires along
    TIMER timer; // since it started or began to leave
    PLAYER_OPTION_KIND kind;
} PLAYER_OPTION;

// Frees the bullets, stops the fire timer, aims the aimed shots up and
// starts the options of a character alone.
void Player_ResetShots(PLAYER *player);

// Switches a team's options on a change of focus: focusing starts its
// focused options anew, unfocusing sends them leaving. The Ghost Team then
// starts its unfocused option, with the position history of player reset
// to its position.
void Player_SwitchOptions(PLAYER *player, bool focused);

// Runs the options and their scripts, and counts their frames.
void Player_UpdateOptions(PLAYER *player);

// Starts the fire timer of player from 0 unless it runs.
void Player_StartFiring(PLAYER *player);

// Runs the fire timer from the 20th frame of the stage, firing on each new
// frame except during a bomb of the Magic Team, Marisa or Alice; restarts
// it while the shot button is held outside a dialogue once it stops after
// 20 frames, and stops it while dying or respawning. The dissolve bomb
// holds the timer as it is.
void Player_UpdateFiring(PLAYER *player);

// Moves the bullets through their behaviors, except during the deathbomb
// freeze. Lasers run down their timers here, and let go of their bullets
// in a dialogue, a bomb or a death.
void Player_UpdateShots(PLAYER *player);

// Draws the bullets in state, in the play area: flying ones with their
// trails, hit ones through Anm_DrawSprite. Shots fired from a side shot at
// SESSION_GAUGE_HIGH1 draw red.
void Player_DrawShots(
    PLAYER *player, PLAYER_BULLET_STATE state, const ANM_DRAW *draw);

// Draws the options in the play area.
void Player_DrawOptions(PLAYER *player, const ANM_DRAW *draw);

// Returns the damage that the shots and the bomb hitboxes of player deal
// this frame to the box of size centered on pos, an enemy, and nothing
// before the state timer has ticked, which leaves *hit_by_bomb unchanged.
// Each shot that touches the box deals its damage, or a fifth of it (at
// least 1) during a bomb; a hit behavior may skip the hit. Lasers deal it
// on even frames and never stop; piercing shots keep hitting at full
// speed; passing shots fly on; other shots stop, slowed to an eighth.
// Bomb hitboxes deal theirs on the frames of their interval, up to their
// max_damage, sparking every 4th hit but for those of trail lasers. The
// sum grows by 6% at SESSION_GAUGE_HIGH1. *damage_taken, the enemy's
// count towards a time orb, drops by player's damage_per_time_orb while
// it reaches it at each hitting shot, each drop leaving a time orb at the
// shot of a side shot at SESSION_GAUGE_LOW1, then grows by the shots'
// damage, at most 50. Sets *hit_by_bomb to whether a bomb hitbox touched it
// while a bomb runs.
int32_t Player_CalcShotDamage(
    PLAYER *player, VEC3 pos, VEC3 size, int32_t *damage_taken,
    bool *hit_by_bomb);
