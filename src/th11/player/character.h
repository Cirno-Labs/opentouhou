#pragma once

#include "th11/anm.h"
#include "th11/frame_timer.h"
#include "th11/player/movement.h"
#include "th11/player/shot_type.h"
#include "th11/player/shots.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdbool.h>
#include <stdint.h>

// Runs the player during a stage: loads its animation and shot type, glides
// it in, moves it, fires its shots and draws it. A hit kills the player
// 8 frames later, and it respawns while lives are left.

// Raised on each calc of a death with no lives left, from the 30th on,
// with no data. The pause scene opens the game over menu on it, which
// pauses gameplay and so stops the raising.
#define PLAYER_EVENT_OUT_OF_LIVES "player/out_of_lives"

// Tells what a collision test found.
typedef enum {
    PLAYER_CONTACT_NONE = 0,
    PLAYER_CONTACT_HIT = 1,
    PLAYER_CONTACT_GRAZE = 2,
} PLAYER_CONTACT;

// Holds a character's sizes and item speed. The numbers come from the
// executable's data, not from the shot type files.
typedef struct {
    // Holds the width of the hitbox, which is also the hit circle's
    // radius.
    float hit_width;
    // Holds how fast attracted items fly to the player.
    float item_speed;
    // Holds the width of the box that attracts items; the box that
    // collects them is half as wide.
    float item_width;
    // Holds the width of the box that attracts items to the focused
    // player.
    float focused_width;
} PLAYER_SIZES;

typedef struct {
    // Records the PLAYER_MODE, which the laser pool reads as an integer.
    int32_t mode;
    // Counts the frames of the current mode.
    FRAME_TIMER state_timer;
    // Counts the frames since the player was created, for focus timing.
    FRAME_TIMER age_timer;
    SHOT_TYPE shot_type;
    // Holds the character's sizes, set as the player is added.
    PLAYER_SIZES sizes;
    // Shows the character, whose script the movement changes.
    ANM_VM primary;
    PLAYER_MOVEMENT movement;
    PLAYER_SHOTS shots;
    // Measures half the hitbox, which lasers test against.
    VEC3 half_size;
    // Marks the PLAYER_FLAG bits, which lasers read.
    uint32_t flags;
    // Counts down the frames in which the player cannot be hit.
    FRAME_TIMER invulnerable_timer;
    // Bounds the hitbox, which the bullets test.
    VEC3 hit_min;
    VEC3 hit_max;
    // Holds where the player died; the bullets around it clear as it
    // respawns.
    VEC3 death_pos;
    // Bounds the box in which items are collected.
    VEC3 collect_min;
    VEC3 collect_max;
    // Bounds the box in which items start to fly to the player.
    VEC3 attract_min;
    VEC3 attract_max;
    // Bounds the box in which items fly to the focused player.
    VEC3 focused_min;
    VEC3 focused_max;
} PLAYER;

extern const PLAYER *const g_Player;

// Clears the player, as Player_Register does first.
void Player_Reset(void);

// Loads plNN.anm and the shot type of g_Session's character and partner,
// creates the movement and shots, and adds the update element (priority 16)
// and the draw element (priority 22). Installs the shot type's power limits
// in g_Session. On failure, frees what it loaded.
RESULT Player_Register(void);

// Lets out the options for the power a new game starts with. Call it
// after Session_StartGame.
void Player_StartGame(void);

// Removes the elements, the movement's and shots' animations, and frees the
// files.
void Player_Remove(void);

// Makes the player alive at once as a stage starts and restarts its
// timers. Resets the options and lets them out again. Drops the special
// flags and the stage clear.
void Player_StartStage(void);

// Sets PLAYER_FLAG_CLEARED as the stage is cleared, which pulls the
// options into the player.
void Player_ClearStage(void);

// Runs the player for one frame: its mode, then the shots.
void Player_Update(void);

// Gives the movement that the replay and the pools borrow.
PLAYER_MOVEMENT *Player_GetMovement(void);

// Gives the shots that the pools damage enemies with.
PLAYER_SHOTS *Player_GetShots(void);

// Clears the player flags in clear, then sets those in set. The specials
// change the player through it (BOMB_INPUT).
void Player_SetFlags(uint32_t clear, uint32_t set);

// Sets the player's mode, keeping its state timer. The specials change
// the player through it (BOMB_INPUT).
void Player_SetMode(PLAYER_MODE mode);

// Makes the player invulnerable for the next frames. The specials change
// the player through it (BOMB_INPUT).
void Player_SetInvulnerableFrames(int32_t frames);

// Hits the player: plays the hit effects and starts PLAYER_MODE_HIT. The
// laser pool calls it once its own test found a hit.
void Player_BeginCollision(void);

// Hits the player as a touching bullet does, unless it is invulnerable.
// Returns PLAYER_CONTACT_HIT, or PLAYER_CONTACT_NONE for a player who
// cannot be hit.
int32_t Player_TakeHit(void);

// Tests a bullet's box of size at pos against the player and returns a
// PLAYER_CONTACT. A hit on a player who can be hit starts the hit, unless
// the player is invulnerable.
int32_t Player_CheckRectangle(VEC3 pos, VEC2 size);

// Tests a bullet's circle of radius at pos as Player_CheckRectangle does.
int32_t Player_CheckCircle(VEC3 pos, float radius);
