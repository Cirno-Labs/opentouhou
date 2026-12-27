#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs Aya: her entry from below the play area, her movement at both
// speeds within it, her sprite and the hit that fails the scene.

// Holds player.anm, Aya's sprite.
#define PLAYER_ANM_SLOT 7
// Holds bullet.anm, whose scripts draw Aya's aim marker and her death.
#define PLAYER_EFFECT_ANM_SLOT 6

typedef enum {
    PLAYER_ENTERING = 0, // rises from y 480 to 400 over 60 frames
    PLAYER_ALIVE = 1,
    // Runs the game at half speed; the scene fails 30 frames on.
    PLAYER_DYING = 2,
} PLAYER_STATE;

// Tells how the aim button slows Aya and the camera's tracking.
typedef enum {
    PLAYER_AIM_OFF = 0,
    PLAYER_AIM_ON = 1, // aim is held: Aya moves at the focused speed
    // photo is held as well: Aya moves at 0.22 of the focused speed.
    PLAYER_AIM_SLOW = 2,
} PLAYER_AIM;

typedef struct {
    ANM_VM vm; // Aya's sprite, drawn at pos while she is not dying
    PLAYER_STATE state;
    VEC3 pos; // in the play area, from its top middle
    // Hold player.sht's speeds, in pixels a frame.
    struct {
        float unfocused;
        float focused;
        float diagonal;
        float diagonal_focused;
    } speed;
    // 0 still, 1 up, 2 down, 3 left, 4 right, then up left, up right, down
    // left and down right.
    int32_t direction;
    PLAYER_AIM aim;
    // Half the size of the box that enemy bullets test, around pos.
    VEC3 hitbox_size;
    FRAME_TIMER state_timer; // since the state began, at the game speed
    ANM_ID aim_vm; // the aim marker of bullet.anm, while aim is held
    // Set once Aya has been dying for 30 frames: the scene failed.
    bool failed;
} PLAYER;

extern const PLAYER *const g_Player;

// Loads player.anm, bullet.anm and player.sht, which gives the speeds and
// the hitbox. A short player.sht fails the load.
RESULT Player_Load(void);

// Starts Aya entering, at the idle sprite, and adds the update element
// (calc priority 11) and the draw element (draw priority 11).
RESULT Player_Register(void);

// Removes both elements, the aim marker and the VMs of both ANM files, and
// clears Aya.
void Player_Remove(void);

// Hits Aya if the box of size centered on pos, an enemy bullet, touches
// her hitbox while she is not dying: she starts dying, the game runs at
// half speed and her death effects start. Returns whether it hit her; th095
// has no graze, so a touch is all that a caller learns.
bool Player_HitIfTouching(VEC3 pos, VEC3 size);
