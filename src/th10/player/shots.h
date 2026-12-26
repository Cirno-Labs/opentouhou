#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"
#include "th10/player/shot_type.h"

#include "core/math/vec.h"

#include <stdint.h>

// Fires, moves and hits with the shots of the player (player/character.h)
// from its shot type, and places the options by power.

#define PLAYER_BULLET_COUNT 128
#define PLAYER_OPTION_COUNT 4
#define PLAYER_SHOT_LAYER 15
// Counts the firing points of lasers: the player, then each option.
#define PLAYER_LASER_COUNT (PLAYER_OPTION_COUNT + 1)

// Holds a point in hundredths of a pixel, as the player and its options
// move.
typedef struct {
    int32_t x;
    int32_t y;
} PLAYER_POINT;

// Holds where homing shots aim: each enemy keeps one, its pos current and
// lost while its flags keep it from the homing shots.
typedef struct {
    VEC3 pos;
    bool lost;
} PLAYER_TARGET;

typedef enum {
    PLAYER_BULLET_FREE = 0,
    PLAYER_BULLET_FLYING = 1,
    PLAYER_BULLET_HIT = 2, // freed when its script ends
} PLAYER_BULLET_STATE;

struct PLAYER_BULLET {
    FRAME_TIMER timer; // since it fired
    VEC3 pos;
    VEC3 velocity; // the step of speed along angle
    float speed;
    float angle;
    PLAYER_BULLET_STATE state;
    ANM_ID vm;
    ANM_ID laser_vm; // a laser's beam, else 0
    // Is the enemy that a homing shot steers to, or nullptr.
    const PLAYER_TARGET *target;
    bool hit_this_frame;
    bool hitting; // a laser that touches an enemy
    const SHOT *shot; // the shot fired into the bullet
};

typedef struct PLAYER_OPTION PLAYER_OPTION;

// Runs on every move of an option of some shot types, after its target is
// set and before it eases there.
typedef void (*PLAYER_OPTION_UPDATE)(PLAYER *player, PLAYER_OPTION *option);

// Holds an option.
struct PLAYER_OPTION {
    bool active;
    PLAYER_POINT target;
    PLAYER_POINT pos;
    PLAYER_POINT offset;
    // Holds the offset while focused, or for Player_HoldOptionOnFocus the
    // place where the option stays.
    PLAYER_POINT offset_focused;
    ANM_ID vm;
    ANM_ID full_power_vm; // the glow of full power, else 0
    int32_t index; // among the options
    bool jump; // goes to its target at once on the next move
    bool was_focused; // on the last update
    PLAYER_OPTION_UPDATE update; // or nullptr
};

// Sets the homing target of bullet to the player's: the enemy that the
// enemy update chose, unless it is more than 224 to either side.
void Player_TargetBullet(PLAYER *player, PLAYER_BULLET *bullet, int32_t frame);

// Steers a flying homing bullet towards its target, turning a fifth of
// the way each frame and changing speed between 4 and 16.
void Player_SteerHomingBullet(PLAYER *player, PLAYER_BULLET *bullet);

// Places a laser fired from an option at that option's position plus the
// shot's offset, less the step it is about to move.
void Player_PinLaserToOption(PLAYER *player, PLAYER_BULLET *bullet);

// Makes option trail the player's position history, eight entries per
// option. Focused, it holds its offset from the player.
void Player_TrailOption(PLAYER *player, PLAYER_OPTION *option);

// Keeps option where it was as the player focuses, until the focus ends,
// and sends its VM interrupt 3 as the focus starts and 6 as it ends.
void Player_HoldOptionOnFocus(PLAYER *player, PLAYER_OPTION *option);

// Gives the player one option per 1.00 of power, at most four, placed by
// the shot type's rows for that count, and starts their glow at full
// power. Ends the glow below full power and the options past the count.
void Player_RefreshOptions(PLAYER *player);

// Moves the active options towards the player's position plus their
// offset for its focus, or the target their update callback sets, by
// option_ease percent of the way (none below 30), or there at once when
// they jump, and keeps their VMs on them.
void Player_MoveOptions(PLAYER *player);

// Runs the fire cycle of player while it is alive: holding the shot button
// starts it, each new frame of it fires the shots of the power level due
// on that frame, and it restarts after 15 frames while the button is held,
// else stops. Clears the homing target in any other state.
void Player_UpdateFiring(PLAYER *player);

// Moves the bullets, runs their update callbacks and keeps their VMs on
// them.
void Player_UpdateShots(PLAYER *player);

// Returns the damage that the bullets, the bomb and the damage sources of
// player deal to an enemy, the box of size centered on pos. Returns 0
// before the state timer has ticked this frame.
int32_t Player_CalcShotDamage(PLAYER *player, VEC3 pos, VEC3 size);
