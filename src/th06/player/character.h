#pragma once

#include "th06/anm.h"
#include "th06/player/shot_type.h"
#include "th06/player/shots.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the player: its movement, its death and respawn, its shots
// (shots.h) and its bomb (bomb.h). Tests its shots and bomb against
// enemies, and enemy bullets and lasers against the player. The shot
// types are compiled in (shot_type.h). The sprite scripts of the shots
// are part of the simulation: a shot ends with its script. Drawing comes
// with graphics.

#define PLAYER_OPTION_COUNT 2

typedef enum {
    PLAYER_ALIVE = 0,
    PLAYER_RESPAWNING = 1,
    PLAYER_DYING = 2,
    // Holds after a respawn, and through every frame of a bomb.
    PLAYER_INVULNERABLE = 3,
} PLAYER_STATE;

typedef enum {
    PLAYER_OPTIONS_NONE = 0, // the power is below 8
    PLAYER_OPTIONS_OUT = 1,
    PLAYER_OPTIONS_SLIDING_IN = 2, // over 8 frames, while focused
    PLAYER_OPTIONS_IN = 3,
    PLAYER_OPTIONS_SLIDING_OUT = 4,
} PLAYER_OPTIONS;

// Tells what a box touched in Player_CheckHit and Player_CheckGraze.
typedef enum {
    PLAYER_CONTACT_NONE = 0,
    PLAYER_CONTACT_BOX = 1, // the hitbox, or the graze area
    PLAYER_CONTACT_CLEARED = 2, // an area of the bomb that clears bullets
} PLAYER_CONTACT;

typedef struct PLAYER {
    ANM_VM vm;
    ANM_VM option_vms[PLAYER_OPTION_COUNT];
    VEC3 pos;
    // Holds the run's shot type, set when the player is created.
    const SHOT_TYPE *shot_type;

    // Holds the boxes that enemy bullets and items test. The sizes are
    // half sizes: a box runs from pos - size to pos + size.
    struct {
        VEC3 hitbox_size;
        VEC3 graze_size;
        VEC3 hitbox_min;
        VEC3 hitbox_max;
        VEC3 graze_min;
        VEC3 graze_max;
    } box;

    struct {
        // Hold the speeds of the shot type. The diagonal speeds are the
        // straight speeds divided by sqrtf(2).
        float speed;
        float speed_focused;
        float speed_diagonal;
        float speed_diagonal_focused;
        // Scale the movement: 0.3 during the bomb of Marisa B, else 1.
        float speed_scale_x;
        float speed_scale_y;
        float last_x; // the horizontal move of the last frame
        bool focused;
    } move;

    struct {
        PLAYER_STATE value;
        // Counts the frames of the death and the respawn, and counts down
        // the frames of PLAYER_INVULNERABLE.
        TIMER timer;
        // Lets a bomb start while it is not 0. It is 8 at the start of a
        // game and 6 after a respawn, and holds while the player is alive.
        // While the player is dying it counts down, which makes it the
        // window for a bomb after a hit, and the death happens at 0. It is
        // 0 while respawning.
        int32_t bomb_window;
        // Holds the frames left of clearing every bullet after a respawn.
        int32_t respawn_clear_frames;
    } state;

    struct {
        PLAYER_OPTIONS state;
        TIMER timer;
        VEC3 pos[PLAYER_OPTION_COUNT];
    } options;

    struct {
        PLAYER_BULLET bullets[PLAYER_BULLET_COUNT];
        // Counts the frames of a burst of shots: -1 when idle, started
        // while the shot button is held, and stopped after 30 frames.
        TIMER fire_timer;
        // Count down the frames left of each laser.
        TIMER laser_timers[PLAYER_LASER_COUNT];
        // Counts the hits on enemies. An effect bursts every few hits.
        uint8_t hit_counter;
    } shots;

    // Holds the position of the lowest enemy that can be shot. The player
    // update resets it to -999, -999, and the enemy update sets it. An x
    // of -100 or less means no target.
    VEC3 homing_target;
} PLAYER;

// Holds what the player asks of the bullets and items in the current
// frame.
typedef struct {
    // Clears every bullet, in each of the 90 frames after a respawn.
    bool clear_bullets;
    // Drops the items of a death at drop_pos, as the bomb window closes.
    bool drop_items;
    bool last_life; // with no life left, which drops full power items
    VEC3 drop_pos;
    // Opens the continue menu: the player respawns with no life left.
    bool out_of_lives;
} PLAYER_RESULT;

extern const PLAYER *const g_Player;

// Adds the update element (priority 7), which runs calc, and the draw
// elements (priorities 5 and 7), and resets g_Player. calc runs
// Player_UpdateState, applies its result and runs Player_UpdateMove. Adding
// loads the sprites of the character, except in a next stage, which keeps them.
// It then places the player at the bottom of the play area, respawning.
RESULT Player_Register(CHAIN_STATUS (*calc)(void *arg));

// Runs the first step of the player update, unless game time is frozen: the
// bomb, the death and respawn, and the state timers. Returns what the player
// asks of the bullets and items in this frame, to apply before
// Player_UpdateMove.
PLAYER_RESULT Player_UpdateState(void);

// Runs the second step of the player update, unless game time is frozen: moves
// the player by the input, then moves its shots and fires.
void Player_UpdateMove(void);

// Removes the three elements. Releases the sprites of the character,
// except in a next stage.
void Player_Remove(void);

// Returns the angle from pos to the player, or pi / 2 when they coincide.
float Player_GetAngleFrom(VEC3 pos);

// Returns the angle from the player to pos, or pi / 2 when they coincide.
float Player_GetAngleTo(VEC3 pos);

// Tests the box of size centered on pos, an enemy bullet or an enemy.
// Returns PLAYER_CONTACT_CLEARED when the box touches a clear area, else
// PLAYER_CONTACT_BOX when it touches the hitbox, else
// PLAYER_CONTACT_NONE. A touch of the hitbox kills the player when it is
// PLAYER_ALIVE, but returns PLAYER_CONTACT_BOX in every state.
PLAYER_CONTACT Player_CheckHit(VEC3 pos, VEC3 size);

// Is like Player_CheckHit, with the box grown by 20 on each side, and
// grazes instead of killing. A touch of the hitbox returns
// PLAYER_CONTACT_NONE while the player is dying or respawning.
PLAYER_CONTACT Player_CheckGraze(VEC3 pos, VEC3 size);

// Tests a laser: the box of size centered on pos, turned by angle around
// origin. A touch of the hitbox kills the player when it is
// PLAYER_ALIVE. Otherwise, with can_graze, a box within 48 pixels of the
// hitbox grazes it, except while the player is dying or respawning.
void Player_CheckLaserHit(
    VEC3 pos, VEC3 size, VEC3 origin, float angle, bool can_graze);

// Returns whether the box of size centered on pos touches the graze box
// while the player is alive or invulnerable.
bool Player_TouchesGrazeBox(VEC3 pos, VEC3 size);

// Returns whether the bomb runs.
bool Player_IsBombing(void);

// Aims the homing shots at pos.
void Player_SetHomingTarget(VEC3 pos);

// Returns Player_CalcShotDamage for the player.
int32_t Player_CalcDamage(VEC3 pos, VEC3 size, bool *hit_by_bomb);
